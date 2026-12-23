#include "sky_light.h"

#include <math.h>
#include <stdint.h>

#include "celestial.h"
#include "moon.h"
#include "sun.h"

#define DEG_PER_RAD ((float)(1.0 / CELESTIAL_RAD_PER_DEG))

/* Direct sunlight: 133.8 klux above the air, 0.21 lost per air mass (IES clear sky, the moon's
 * figure too), relative air mass of Kasten and Young (1989). */
#define SUN_SPACE_LUX 133800.0f
#define CLEAR_SKY_EXTINCTION_PER_AIR_MASS 0.21f
#define AIR_MASS_HORIZON_TERM 0.50572f
#define AIR_MASS_ALTITUDE_OFFSET_DEG 6.07995f
#define AIR_MASS_EXPONENT -1.6364f
#define SUN_RADIUS_DEG 0.267f

/* Extra loss per air mass of red and blue against green: Rayleigh optical depth 0.064, 0.097 and
 * 0.193 at 610, 550 and 465 nm. Reddens the sun from 5800 K to about 2400 K at the horizon. */
#define RED_OVER_GREEN_PER_AIR_MASS 0.034f
#define BLUE_OVER_GREEN_PER_AIR_MASS -0.096f

#define STARLIGHT_LUX 0.001f /* stars and airglow; half the usual dark-site figure */
/* A full moon high up makes the sky 18 mag per square arcsecond, 0.02 lux in all. */
#define MOONLIT_SKY_FRACTION 0.09f
static const Rgbf MOON_HUE = { 1.41f, 0.92f, 0.59f }; /* 4100 K */

/* Skylight against the sun's altitude. Up to 5 degrees: the horizontal illuminance table of the
 * Explanatory Supplement to the Astronomical Almanac, less the direct sun; from 20 degrees the
 * IES clear sky, 800 + 15500 sqrt(sin h). Interpolated in the logarithm. The hues are tuned by
 * eye: glow at sunset, ozone blue in twilight, colourless stars. */
typedef struct {
    float altitude_deg, lux;
    Rgbf hue;
} SkyRow;
static const SkyRow SKY_ROWS[] = {
    { -24.0f, 0.00001f, { 1.00f, 1.00f, 1.00f } }, { -18.0f, 0.000645f, { 0.85f, 0.95f, 1.40f } },
    { -15.0f, 0.00202f, { 0.62f, 0.88f, 1.90f } }, { -12.0f, 0.00806f, { 0.55f, 0.85f, 2.10f } },
    { -9.0f, 0.116f, { 0.55f, 0.85f, 2.10f } },    { -6.0f, 3.41f, { 0.66f, 0.86f, 1.95f } },
    { -3.0f, 79.1f, { 1.00f, 0.86f, 1.45f } },     { 0.0f, 759.0f, { 1.35f, 0.88f, 0.95f } },
    { 2.0f, 1840.0f, { 1.32f, 0.89f, 0.92f } },    { 5.0f, 3200.0f, { 1.20f, 0.92f, 0.95f } },
    { 20.0f, 9865.0f, { 0.62f, 0.95f, 1.75f } },   { 40.0f, 13230.0f, { 0.52f, 0.95f, 1.95f } },
    { 90.0f, 16300.0f, { 0.52f, 0.95f, 1.95f } },
};
enum { SKY_ROW_COUNT = sizeof SKY_ROWS / sizeof SKY_ROWS[0] };

/* Limiting magnitude from sky luminance: 7.93 - 5 log10(10^(4.316 - B/5) + 1), B in magnitudes
 * per square arcsecond = 12.58 - 2.5 log10(cd/m^2); a uniform sky gives lux / pi cd/m^2. */
#define LIMIT_MAGNITUDE_BLACK_SKY 7.93f
#define LIMIT_SKY_TERM 4.316f
#define MAG_ARCSEC2_OF_1_CD_M2 12.58f

static float sun_lux_at(float altitude_deg);
static Rgbf sun_hue_at(float altitude_deg);
static float air_mass(float altitude_deg);
static void add_sunlit_sky(SkyLight *light, float altitude_deg);
static float limiting_magnitude(float sky_lux);
static float mean_facing(Vec3 direction);

SkyLight sky_light_at(const SimClock *clock) {
    const double calendar_day = clock_calendar_day(clock);
    return sky_light_from(sun_direction(clock->day_of_year, clock->day_s, SITE_LATITUDE_RAD),
                          moon_direction(calendar_day, SITE_LATITUDE_RAD),
                          moon_phase_angle_rad(calendar_day));
}

SkyLight sky_light_from(Vec3 sun_dir, Vec3 moon_dir, float moon_phase_rad) {
    const float sun_altitude_deg = celestial_altitude_rad(sun_dir) * DEG_PER_RAD;
    const float moon_altitude_rad = celestial_altitude_rad(moon_dir);
    SkyLight light = { .sun_dir = sun_dir, .moon_dir = moon_dir };
    light.sun_lux = sun_lux_at(sun_altitude_deg);
    light.sun_rgb = sun_hue_at(sun_altitude_deg);
    light.moon_lux = moon_illuminance_lux(moon_phase_rad, moon_altitude_rad);
    light.moon_rgb = rgbf_hue(MOON_HUE);
    add_sunlit_sky(&light, sun_altitude_deg);
    light.sky_lux += STARLIGHT_LUX + MOONLIT_SKY_FRACTION * light.moon_lux;
    light.limiting_magnitude = limiting_magnitude(light.sky_lux);
    return light;
}

float sky_light_ground_lux(const SkyLight *light) {
    return light->sun_lux * fmaxf(light->sun_dir.z, 0) + light->sky_lux +
           light->moon_lux * fmaxf(light->moon_dir.z, 0);
}

Rgbf sky_light_mean(const SkyLight *light) {
    const float sun_lux = light->sun_lux * mean_facing(light->sun_dir);
    const float moon_lux = light->moon_lux * mean_facing(light->moon_dir);
    const Rgbf direct =
        rgbf_add(rgbf_scaled(light->sun_rgb, sun_lux), rgbf_scaled(light->moon_rgb, moon_lux));
    return rgbf_add(direct, rgbf_scaled(light->sky_rgb, light->sky_lux));
}

/* The disc sinks behind the horizon over half a degree, so the light does not switch off. */
static float sun_lux_at(float altitude_deg) {
    const float risen = clampf(0.5f + 0.5f * altitude_deg / SUN_RADIUS_DEG, 0, 1);
    if (risen <= 0) {
        return 0;
    }
    const float loss = CLEAR_SKY_EXTINCTION_PER_AIR_MASS * air_mass(altitude_deg);
    return SUN_SPACE_LUX * expf(-loss) * risen;
}

static Rgbf sun_hue_at(float altitude_deg) {
    const float mass = air_mass(fmaxf(altitude_deg, -SUN_RADIUS_DEG));
    return rgbf_hue((Rgbf){ expf(RED_OVER_GREEN_PER_AIR_MASS * mass), 1,
                            expf(BLUE_OVER_GREEN_PER_AIR_MASS * mass) });
}

/* 1 at the zenith, 38 at the horizon; not for altitudes below the disc's last edge */
static float air_mass(float altitude_deg) {
    const float horizon_term = AIR_MASS_HORIZON_TERM *
                               powf(altitude_deg + AIR_MASS_ALTITUDE_OFFSET_DEG, AIR_MASS_EXPONENT);
    return 1.0f / (sinf(altitude_deg / DEG_PER_RAD) + horizon_term);
}

static void add_sunlit_sky(SkyLight *light, float altitude_deg) {
    int32_t upper = 1;
    while (upper < SKY_ROW_COUNT - 1 && altitude_deg > SKY_ROWS[upper].altitude_deg) {
        upper++;
    }
    const SkyRow *below = &SKY_ROWS[upper - 1], *above = &SKY_ROWS[upper];
    const float t = clampf(
        (altitude_deg - below->altitude_deg) / (above->altitude_deg - below->altitude_deg), 0, 1);
    light->sky_lux = expf(lerpf(logf(below->lux), logf(above->lux), t));
    light->sky_rgb = rgbf_hue(rgbf_add(rgbf_scaled(below->hue, 1 - t), rgbf_scaled(above->hue, t)));
}

static float limiting_magnitude(float sky_lux) {
    const float luminance_cd_m2 = sky_lux / ((float)CELESTIAL_TAU / 2);
    const float sky_mag_arcsec2 = MAG_ARCSEC2_OF_1_CD_M2 - 2.5f * log10f(luminance_cd_m2);
    return LIMIT_MAGNITUDE_BLACK_SKY -
           5 * log10f(powf(10, LIMIT_SKY_TERM - sky_mag_arcsec2 / 5) + 1);
}

static float mean_facing(Vec3 direction) {
    const float on_level = fmaxf(direction.z, 0);
    const float on_upright = sqrtf(fmaxf(1 - direction.z * direction.z, 0));
    return 0.5f * (on_level + on_upright);
}
