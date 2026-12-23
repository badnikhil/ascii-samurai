#include "sky_light.h"

#include <math.h>
#include <stdbool.h>
#include <stdint.h>

#include "celestial.h"
#include "moon.h"
#include "sun.h"

#define DEG_PER_RAD ((float)(1.0 / CELESTIAL_RAD_PER_DEG))

/* direct sunlight above the air (IES) */
#define SUN_SPACE_LUX 133800.0f
#define SUN_RADIUS_DEG 0.267f

/* Extra loss per air mass of red and blue against green: Rayleigh optical depth 0.064, 0.097 and
 * 0.193 at 610, 550 and 465 nm. Reddens the sun from 5800 K to about 2400 K at the horizon. */
#define RED_OVER_GREEN_PER_AIR_MASS 0.034f
#define BLUE_OVER_GREEN_PER_AIR_MASS -0.096f

#define STARLIGHT_LUX 0.001f /* stars and airglow; half the usual dark-site figure */
/* A full moon high up makes the sky 18 mag per square arcsecond, 0.02 lux in all. */
#define MOONLIT_SKY_FRACTION 0.09f
/* It comes up over the width of its disc, like the sun, from the instant it is above the horizon.
 */
#define MOONRISE_DEG 0.53f
static const Rgbf MOON_HUE = { 1.41f, 0.92f, 0.59f }; /* 4100 K */

/* Kasten and Czeplak (1980), ten years of measurements in Hamburg: clouds that cover the part c of
 * the sky leave 1 - 0.75 c^3.4 of the light on level ground, and of that 0.3 + 0.7 c^2 comes from
 * the whole sky; so of the direct part 1 - c^2 is left. */
#define CLOUD_LOSS 0.75f
#define CLOUD_LOSS_POWER 3.4f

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

static float sun_lux_at(float altitude_deg);
static void add_sunlit_sky(SkyLight *light, float altitude_deg);
static float mean_facing(Vec3 direction);
static Rgbf direct_on_ground(const SkyLight *light);

SkyLight sky_light_at(const SimClock *clock) {
    const double calendar_day = clock_calendar_day(clock);
    return sky_light_from(sun_direction(clock->day_of_year, clock->day_s, SITE_LATITUDE_RAD),
                          moon_direction(calendar_day, SITE_LATITUDE_RAD),
                          moon_phase_angle_rad(calendar_day));
}

SkyLight sky_light_from(Vec3 sun_dir, Vec3 moon_dir, float moon_phase_rad) {
    const float sun_altitude_deg = celestial_altitude_rad(sun_dir) * DEG_PER_RAD;
    const float moon_altitude_rad = celestial_altitude_rad(moon_dir);
    SkyLight light = { .sun_dir = sun_dir, .moon_dir = moon_dir, .moon_phase_rad = moon_phase_rad };
    light.sun_lux = sun_lux_at(sun_altitude_deg);
    light.sun_rgb = sky_light_hue_from(sun_altitude_deg / DEG_PER_RAD);
    light.moon_lux = moon_illuminance_lux(moon_phase_rad, moon_altitude_rad) *
                     clampf(moon_altitude_rad * DEG_PER_RAD / MOONRISE_DEG, 0, 1);
    light.moon_rgb = rgbf_hue(MOON_HUE);
    add_sunlit_sky(&light, sun_altitude_deg);
    light.sky_lux += STARLIGHT_LUX + MOONLIT_SKY_FRACTION * light.moon_lux;
    return light;
}

/* What the clouds take from the beams and do not swallow comes down from the sky, each colour by
 * itself. */
SkyLight sky_light_under_clouds(const SkyLight *clear, float cloud_cover) {
    if (cloud_cover <= 0) {
        return *clear;
    }
    const float through = 1 - CLOUD_LOSS * powf(cloud_cover, CLOUD_LOSS_POWER);
    const Rgbf all = rgbf_add(direct_on_ground(clear), rgbf_scaled(clear->sky_rgb, clear->sky_lux));
    SkyLight light = *clear;
    light.cloud_cover = cloud_cover;
    light.sun_lux *= through * sky_light_open_part(&light);
    light.moon_lux *= through * sky_light_open_part(&light);
    const Rgbf from_sky =
        rgbf_add(rgbf_scaled(all, through), rgbf_scaled(direct_on_ground(&light), -1));
    light.sky_lux = rgbf_luminance(from_sky);
    light.sky_rgb = rgbf_hue(from_sky);
    return light;
}

float sky_light_through_air(float altitude_rad) {
    const float mass = celestial_air_mass(fmaxf(altitude_rad * DEG_PER_RAD, -SUN_RADIUS_DEG));
    return expf(-CLEAR_SKY_EXTINCTION_PER_AIR_MASS * mass);
}

Rgbf sky_light_hue_from(float altitude_rad) {
    const float mass = celestial_air_mass(fmaxf(altitude_rad * DEG_PER_RAD, -SUN_RADIUS_DEG));
    return rgbf_hue((Rgbf){ expf(RED_OVER_GREEN_PER_AIR_MASS * mass), 1,
                            expf(BLUE_OVER_GREEN_PER_AIR_MASS * mass) });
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

/* The change from the sun to the moon cannot be seen: both are far weaker than the sky then. */
SkyShade sky_light_shade(const SkyLight *light) {
    const float sun_lux = light->sun_lux * mean_facing(light->sun_dir);
    const float moon_lux = light->moon_lux * mean_facing(light->moon_dir);
    const bool is_sun = sun_lux >= moon_lux;
    const Rgbf all = sky_light_mean(light);
    const Rgbf direct =
        is_sun ? rgbf_scaled(light->sun_rgb, sun_lux) : rgbf_scaled(light->moon_rgb, moon_lux);
    return (SkyShade){ is_sun ? light->sun_dir : light->moon_dir,
                       { fmaxf(1 - direct.r / all.r, 0), fmaxf(1 - direct.g / all.g, 0),
                         fmaxf(1 - direct.b / all.b, 0) },
                       rgbf_luminance(direct) / rgbf_luminance(all) };
}

/* The disc sinks behind the horizon over half a degree, so the light does not switch off. */
static float sun_lux_at(float altitude_deg) {
    const float risen = clampf(0.5f + 0.5f * altitude_deg / SUN_RADIUS_DEG, 0, 1);
    if (risen <= 0) {
        return 0;
    }
    return SUN_SPACE_LUX * sky_light_through_air(altitude_deg / DEG_PER_RAD) * risen;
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

/* sun and moon on level ground, lux times colour */
static Rgbf direct_on_ground(const SkyLight *light) {
    return rgbf_add(rgbf_scaled(light->sun_rgb, light->sun_lux * fmaxf(light->sun_dir.z, 0)),
                    rgbf_scaled(light->moon_rgb, light->moon_lux * fmaxf(light->moon_dir.z, 0)));
}

static float mean_facing(Vec3 direction) {
    const float on_level = fmaxf(direction.z, 0);
    const float on_upright = sqrtf(fmaxf(1 - direction.z * direction.z, 0));
    return 0.5f * (on_level + on_upright);
}
