#include "check.h"

#include <math.h>
#include <stddef.h>
#include <string.h>

#include "celestial.h"
#include "sky_light.h"

#define NEW_MOON_DAY 172
#define NEW_MOON_PHASE ((float)CELESTIAL_TAU / 2)
#define RAD ((float)CELESTIAL_RAD_PER_DEG)

static Vec3 at_altitude(float altitude_deg);
static SkyLight moonless(float sun_altitude_deg);
static SkyLight moonlit(float moon_altitude_deg, float phase_deg);
static SimClock clock_at(int32_t day, float hour);

/* the figures of the task: noon, sunset, end of civil twilight, moons high up, moonless */
TEST(light_has_the_known_values_at_key_moments) {
    const SimClock noon_clock = clock_at(NEW_MOON_DAY, 12);
    const SkyLight noon = sky_light_at(&noon_clock);
    CHECK_REL(noon.sun_lux * noon.sun_dir.z, 98000.0f, 0.15f);
    CHECK_REL(noon.sky_lux, 15000.0f, 0.15f);
    const SkyLight sunset = moonless(-0.833f), civil = moonless(-6), night = moonless(-40);
    CHECK_REL(sky_light_ground_lux(&sunset), 400.0f, 0.15f);
    CHECK_REL(sky_light_ground_lux(&civil), 3.4f, 0.15f);
    CHECK_REL(sky_light_ground_lux(&night), 0.001f, 0.15f);
    const SkyLight full = moonlit(60, 0), quarter = moonlit(60, 90);
    CHECK_REL(full.moon_lux * full.moon_dir.z, 0.2f, 0.15f);
    CHECK_REL(quarter.moon_lux * quarter.moon_dir.z, 0.02f, 0.15f);
}

/* the real clock, sun and moon: midnight of the first full moon and of the new moon */
TEST(midnight_is_moonlit_on_day_187_and_starlit_on_day_172) {
    const SimClock full_clock = clock_at(187, 0), new_clock = clock_at(NEW_MOON_DAY, 0);
    const SkyLight full = sky_light_at(&full_clock), dark = sky_light_at(&new_clock);
    CHECK_REL(sky_light_ground_lux(&full), 0.117f, 0.05f);
    CHECK_REL(sky_light_ground_lux(&dark), 0.001f, 0.05f);
    CHECK_NEAR(full.moon_dir.z, 0.53f, 0.05f); /* 32 degrees up at 35 N */
    CHECK(full.moon_rgb.r > full.moon_rgb.g && full.moon_rgb.g > full.moon_rgb.b); /* 4100 K */
}

TEST(sky_is_blue_at_noon_and_reddish_at_sunset) {
    const SkyLight noon = moonless(78), morning = moonless(40), sunset = moonless(0);
    CHECK(morning.sky_rgb.b > 2 * morning.sky_rgb.r);
    CHECK(noon.sky_rgb.b > 2 * noon.sky_rgb.r);
    CHECK(sunset.sky_rgb.r > sunset.sky_rgb.g && sunset.sky_rgb.r > 1.2f * sunset.sky_rgb.b);
}

TEST(ground_light_adds_sun_sky_and_moon_by_the_height_they_stand_at) {
    const SkyLight light = { .sun_dir = { 0.8f, 0, 0.6f },
                             .moon_dir = { 0, 0.6f, 0.8f },
                             .sun_lux = 100,
                             .sky_lux = 7,
                             .moon_lux = 10 };
    CHECK_NEAR(sky_light_ground_lux(&light), 60 + 7 + 8, 1e-4f);
}

/* what a shadow leaves is the sky's light and no less: together with the direct light it is all */
TEST(shadow_takes_the_direct_light_only_and_is_bluer) {
    const SkyLight noon = moonless(78), low = moonless(10), night = moonlit(30, 0);
    const SkyLight *const LIGHTS[] = { &noon, &low, &night };
    for (int32_t i = 0; i < 3; i++) {
        const SkyLight *light = LIGHTS[i];
        const SkyShade shade = sky_light_shade(light);
        const Rgbf all = sky_light_mean(light);
        CHECK_REL(shade.left.r * all.r, light->sky_lux * light->sky_rgb.r, 1e-3f);
        CHECK_REL(shade.left.g * all.g, light->sky_lux * light->sky_rgb.g, 1e-3f);
        CHECK_REL(shade.left.b * all.b, light->sky_lux * light->sky_rgb.b, 1e-3f);
        CHECK(shade.left.b > 1.5f * shade.left.r);
        CHECK(shade.direct > 0.75f);
        CHECK(i < 2 ? shade.to_light.z == light->sun_dir.z : shade.to_light.z == light->moon_dir.z);
    }
    const SkyLight dark = moonless(-30);
    CHECK_NEAR(sky_light_shade(&dark).direct, 0, 1e-6f);
    CHECK_NEAR(sky_light_shade(&dark).left.g, 1, 1e-6f);
}

/* "Solar illumination on horizontal surface", Explanatory Supplement to the Astronomical Almanac */
TEST(ground_light_follows_the_standard_table_from_noon_to_night) {
    static const struct {
        float altitude_deg, lux;
    } TABLE[] = {
        { 90, 129000 }, { 70, 114000 },      { 50, 87400 },  { 30, 46300 },    { 20, 27400 },
        { 15, 19200 },  { 10, 11100 },       { 7, 6840 },    { 5, 4540 },      { 3, 2690 },
        { 1, 1270 },    { 0, 759 },          { -1.5f, 281 }, { -4.5f, 17.8f }, { -7.5f, 0.613f },
        { -9, 0.116f }, { -10.5f, 0.0264f },
    };
    for (size_t i = 0; i < sizeof TABLE / sizeof TABLE[0]; i++) {
        const SkyLight light = moonless(TABLE[i].altitude_deg);
        CHECK_REL(sky_light_ground_lux(&light), TABLE[i].lux, 0.3f);
    }
}

/* Twilight itself falls 20 % a minute; what must not happen is a jump from one step to the next.
 * On day 303 a thin moon rises into a dark sky, at 04:55. */
TEST(light_never_jumps_between_steps_through_a_day) {
    static const int32_t DAYS[] = { NEW_MOON_DAY, 187, 303 };
    for (size_t i = 0; i < sizeof DAYS / sizeof DAYS[0]; i++) {
        SimClock clock = clock_at(DAYS[i], 0);
        SkyLight light = sky_light_at(&clock);
        Rgbf before = sky_light_mean(&light);
        float worst = 0, worst_hue = 0;
        for (int32_t second = 0; second < 86400; second++) {
            clock_step(&clock);
            light = sky_light_at(&clock);
            const Rgbf now = sky_light_mean(&light);
            const Rgbf hue = rgbf_hue(now), hue_before = rgbf_hue(before);
            const float moved = fabsf(hue.r - hue_before.r) + fabsf(hue.b - hue_before.b);
            worst = fmaxf(worst, fabsf(rgbf_luminance(now) / rgbf_luminance(before) - 1));
            worst_hue = fmaxf(worst_hue, moved);
            before = now;
        }
        CHECK(worst < 0.005f);
        CHECK(worst_hue < 0.005f);
    }
}

TEST(light_falls_from_noon_to_astronomical_dusk_without_a_moon) {
    float before = INFINITY;
    int32_t rises = 0;
    for (float altitude = 90; altitude >= -30; altitude -= 0.05f) {
        const SkyLight light = moonless(altitude);
        rises += sky_light_ground_lux(&light) > before;
        before = sky_light_ground_lux(&light);
    }
    CHECK_INT(rises, 0);
}

TEST(colour_goes_from_white_at_noon_through_orange_to_deep_blue) {
    const SkyLight noon = moonless(78), low = moonless(4), dusk = moonless(-8);
    const Rgbf at_noon = rgbf_hue(sky_light_mean(&noon));
    const Rgbf at_low = rgbf_hue(sky_light_mean(&low));
    const Rgbf at_dusk = rgbf_hue(sky_light_mean(&dusk));
    CHECK_NEAR(at_noon.r, 1, 0.15f);
    CHECK_NEAR(at_noon.b, 1, 0.15f);
    CHECK(at_low.r > 1.15f && at_low.b < 0.6f);
    CHECK(at_dusk.r < 0.8f && at_dusk.b > 1.8f);
}

/* a 2500 K black body has linear sRGB (1, 0.36, 0.07) */
TEST(sun_on_the_horizon_has_the_colour_of_2500_kelvin) {
    const SkyLight light = moonless(0);
    CHECK_NEAR(light.sun_rgb.g / light.sun_rgb.r, 0.36f, 0.1f);
    CHECK(light.sun_rgb.b / light.sun_rgb.r < 0.1f);
    CHECK_NEAR(rgbf_luminance(light.sun_rgb), 1, 1e-4f);
}

/* 2 lux of red sun on an upright face at the horizon count half; a zenith sun half as well */
TEST(mean_light_counts_level_ground_and_upright_faces_alike) {
    const Rgbf red = { 1, 0, 0 };
    const SkyLight low = { .sun_dir = { 1, 0, 0 }, .sun_lux = 2, .sun_rgb = red };
    const SkyLight high = { .sun_dir = { 0, 0, 1 }, .sun_lux = 2, .sun_rgb = red };
    const SkyLight slanted = { .sun_dir = { 0.6f, 0, 0.8f }, .sun_lux = 2, .sun_rgb = red };
    CHECK_NEAR(sky_light_mean(&low).r, 1, 1e-5f);
    CHECK_NEAR(sky_light_mean(&high).r, 1, 1e-5f);
    CHECK_NEAR(sky_light_mean(&slanted).r, 1.4f, 1e-5f);
}

/* Kasten and Czeplak: a covered sky lets a quarter through, 5/8 of cover 85 %. What a cloud takes
 * from the sun comes from the sky instead, colour by colour, so the light is no bluer or redder. */
TEST(clouds_take_the_sun_first_and_leave_a_quarter_of_the_light) {
    static const struct {
        float cover, of_all, of_sun;
    } KNOWN[] = { { 0.5f, 0.929f, 0.697f }, { 0.625f, 0.848f, 0.517f }, { 1, 0.25f, 0 } };
    const SkyLight clear = moonless(50);
    for (size_t i = 0; i < sizeof KNOWN / sizeof KNOWN[0]; i++) {
        const SkyLight light = sky_light_under_clouds(&clear, KNOWN[i].cover);
        CHECK_REL(sky_light_ground_lux(&light) / sky_light_ground_lux(&clear), KNOWN[i].of_all,
                  0.005);
        CHECK_NEAR(light.sun_lux / clear.sun_lux, KNOWN[i].of_sun, 0.002);
        const float red_of_sun = light.sun_lux * light.sun_dir.z * light.sun_rgb.r;
        const float clear_red_of_sun = clear.sun_lux * clear.sun_dir.z * clear.sun_rgb.r;
        CHECK_REL(red_of_sun + light.sky_lux * light.sky_rgb.r,
                  KNOWN[i].of_all * (clear_red_of_sun + clear.sky_lux * clear.sky_rgb.r), 0.005);
    }
}

TEST(open_sky_has_the_light_of_before_to_the_last_bit) {
    const SkyLight clear = moonlit(30, 20), light = sky_light_under_clouds(&clear, 0);
    CHECK(!memcmp(&light, &clear, sizeof light));
    CHECK_NEAR(sky_light_open_part(&light), 1.0, 0.0);
}

TEST(clouds_take_the_moon_like_the_sun) {
    const SkyLight clear = moonlit(50, 0), half = sky_light_under_clouds(&clear, 0.5f);
    CHECK_NEAR(half.moon_lux / clear.moon_lux, 0.697, 0.002);
    CHECK_NEAR(sky_light_under_clouds(&clear, 1).moon_lux, 0.0, 0.0);
}

/* grey instead of blue at noon; no shadow is left */
TEST(covered_sky_is_grey) {
    const SkyLight clear = moonless(78), covered = sky_light_under_clouds(&clear, 1);
    CHECK(clear.sky_rgb.b > 2 * clear.sky_rgb.r);
    CHECK_NEAR(covered.sky_rgb.b / covered.sky_rgb.r, 1.0, 0.25);
    const SkyShade shade = sky_light_shade(&covered);
    CHECK_NEAR(shade.direct, 0.0, 1e-4);
    CHECK_NEAR(shade.left.g, 1.0, 1e-3);
}

static Vec3 at_altitude(float altitude_deg) {
    return (Vec3){ cosf(altitude_deg * RAD), 0, sinf(altitude_deg * RAD) };
}

static SkyLight moonless(float sun_altitude_deg) {
    return sky_light_from(at_altitude(sun_altitude_deg), at_altitude(-30), NEW_MOON_PHASE);
}

static SkyLight moonlit(float moon_altitude_deg, float phase_deg) {
    return sky_light_from(at_altitude(-40), at_altitude(moon_altitude_deg), phase_deg * RAD);
}

static SimClock clock_at(int32_t day, float hour) {
    SimClock clock;
    clock_init(&clock);
    clock_set_calendar(&clock, day, (double)hour * CLOCK_HOUR_S);
    return clock;
}
