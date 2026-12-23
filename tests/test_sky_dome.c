/* the colours of the sky: what is where at noon, at sunset and after it */
#include "check.h"

#include <math.h>

#include "celestial.h"
#include "sky_dome.h"

#define SUMMER_DAY 172

static SkyDome dome_with_sun_at(float altitude_deg, float azimuth_deg);
static Vec3 toward(float altitude_deg, float azimuth_deg);
static float brightness(const SkyDome *sky, float altitude_deg, float azimuth_deg);

TEST(noon_sky_is_deep_blue_above_and_pale_and_brighter_at_the_horizon) {
    const SkyDome sky = dome_with_sun_at(60, 180);
    const Rgbf above = sky_dome_light(&sky, toward(80, 0)),
               low = sky_dome_light(&sky, toward(1, 0));
    CHECK(above.b > 4 * above.r);
    CHECK(low.b < 3 * low.r);
    CHECK(rgbf_luminance(low) > 2 * rgbf_luminance(above));
}

TEST(setting_sun_glows_warm_on_its_side_only) {
    const SkyDome sky = dome_with_sun_at(0, 270);
    const Rgbf west = sky_dome_light(&sky, toward(3, 270)),
               east = sky_dome_light(&sky, toward(3, 90));
    CHECK(west.r > 3 * west.b);
    CHECK(west.r > 5 * east.r);
    const Rgbf above = sky_dome_light(&sky, toward(80, 0));
    CHECK(above.b > above.r);
}

/* On the sun's far side: dark at the bottom, rosy over it; the dark part grows as the sun sinks. */
TEST(shadow_of_the_earth_climbs_opposite_the_sun_with_a_belt_over_it) {
    float before = 0;
    for (float sun = -2; sun >= -6; sun -= 2) {
        const SkyDome sky = dome_with_sun_at(sun, 270);
        float rosiest = 0, rosiest_at = 0;
        for (float up = 0; up < 40; up += 0.5f) {
            const Rgbf light = sky_dome_light(&sky, toward(up, 90));
            const float rose = light.r / light.g;
            if (rose > rosiest) {
                rosiest = rose;
                rosiest_at = up;
            }
        }
        CHECK(rosiest_at > before + 1);
        CHECK(brightness(&sky, 0, 90) < 0.8f * brightness(&sky, rosiest_at, 90));
        CHECK(brightness(&sky, 0, 90) < 0.5f * brightness(&sky, 0, 270));
        before = rosiest_at;
    }
}

/* the glow is gone in the dark, and the sky the same on every side */
TEST(moonless_night_has_no_side) {
    const SkyDome sky = dome_with_sun_at(-30, 300);
    CHECK_REL(brightness(&sky, 5, 300), brightness(&sky, 5, 120), 1e-4f);
    CHECK(brightness(&sky, 5, 300) > brightness(&sky, 80, 300));
}

TEST(bright_moon_has_a_halo_and_a_thin_one_none) {
    const Vec3 sun = toward(-40, 0), moon = toward(40, 180);
    const SkyLight full = sky_light_from(sun, moon, 0), thin = sky_light_from(sun, moon, 3.0f);
    const SkyDome by_full = sky_dome_of(&full, sun, moon), by_thin = sky_dome_of(&thin, sun, moon);
    CHECK(brightness(&by_full, 40, 180) > 2 * brightness(&by_full, 40, 0));
    CHECK_REL(brightness(&by_thin, 40, 180), brightness(&by_thin, 40, 0), 0.05f);
}

/* an even grey, three times as bright overhead as low down, and no side where the sun is */
TEST(covered_sky_is_grey_and_the_same_on_every_side) {
    const Vec3 sun = toward(20, 270), moon = toward(40, 180);
    const SkyLight clear = sky_light_from(sun, moon, 0), light = sky_light_under_clouds(&clear, 1);
    const SkyDome sky = sky_dome_of(&light, sun, moon);
    CHECK_REL(brightness(&sky, 20, 270), brightness(&sky, 20, 90), 1e-3f);
    CHECK_REL(brightness(&sky, 89, 0), 3 * brightness(&sky, 0, 0), 0.1f);
    const Rgbf above = sky_dome_light(&sky, toward(80, 0));
    CHECK_NEAR(above.b / above.r, 1, 0.25f);
}

/* nor is there the shadow of the earth at dusk, or a halo about the full moon */
TEST(covered_dusk_and_moonlit_night_are_the_same_on_every_side) {
    const Vec3 suns[] = { toward(-3, 270), toward(-40, 270) }, moon = toward(20, 90);
    for (int32_t i = 0; i < 2; i++) {
        const SkyLight clear = sky_light_from(suns[i], moon, 0);
        const SkyLight light = sky_light_under_clouds(&clear, 1);
        const SkyDome sky = sky_dome_of(&light, suns[i], moon);
        for (float altitude_deg = 2; altitude_deg < 30; altitude_deg += 6) {
            const float east = brightness(&sky, altitude_deg, 90);
            CHECK_REL(east, brightness(&sky, altitude_deg, 270), 1e-3f);
            CHECK_REL(east, brightness(&sky, altitude_deg, 0), 1e-3f);
        }
    }
}

/* a step of the clock is at most a quarter of one level of 255 anywhere, or the sky would band */
TEST(sky_changes_smoothly_through_the_evening) {
    SimClock clock;
    clock_init(&clock);
    clock_set_calendar(&clock, SUMMER_DAY, 18 * CLOCK_HOUR_S);
    const Vec3 looks[] = { toward(0, 300), toward(3, 330), toward(10, 60), toward(4, 90),
                           toward(60, 0) };
    float before[5] = { 0 }, worst = 0;
    while (clock.day_s < 21 * CLOCK_HOUR_S) {
        const SkyLight light = sky_light_at(&clock);
        const SkyDome sky = sky_dome_of(&light, light.sun_dir, light.moon_dir);
        for (int32_t i = 0; i < 5; i++) {
            const float now = rgbf_luminance(sky_dome_light(&sky, looks[i]));
            worst = before[i] > 0 ? fmaxf(worst, fabsf(now / before[i] - 1)) : worst;
            before[i] = now;
        }
        clock_step(&clock);
    }
    CHECK(worst < 0.005f);
}

TEST(no_direction_is_ever_darker_than_black_or_not_a_number) {
    int32_t bad = 0;
    for (float sun = -90; sun <= 90; sun += 1.5f) {
        const SkyDome sky = dome_with_sun_at(sun, 300);
        for (float up = 0; up <= 90; up += 5) {
            for (float round = 0; round < 360; round += 15) {
                const Rgbf light = sky_dome_light(&sky, toward(up, round));
                bad += !(light.r > 0 && light.g > 0 && light.b > 0 && light.r < 100);
            }
        }
    }
    CHECK_INT(bad, 0);
}

static SkyDome dome_with_sun_at(float altitude_deg, float azimuth_deg) {
    const Vec3 sun = toward(altitude_deg, azimuth_deg), moon = toward(-60, 0);
    const SkyLight light = sky_light_from(sun, moon, PI_F);
    return sky_dome_of(&light, sun, moon);
}

static Vec3 toward(float altitude_deg, float azimuth_deg) {
    const float altitude = altitude_deg * PI_F / 180, azimuth = azimuth_deg * PI_F / 180;
    return (Vec3){ cosf(altitude) * sinf(azimuth), cosf(altitude) * cosf(azimuth), sinf(altitude) };
}

static float brightness(const SkyDome *sky, float altitude_deg, float azimuth_deg) {
    return rgbf_luminance(sky_dome_light(sky, toward(altitude_deg, azimuth_deg)));
}
