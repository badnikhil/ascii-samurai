#include "check.h"

#include <math.h>

#include "eye.h"

#define STEP_S (1.0f / 60)
#define NOON_LUX 70000.0f
#define FULL_MOON_LUX 0.15f
#define MOONLESS_LUX 0.001f

static SkyLight grey_light(float lux);
static float exposure_of(const Eye *eye, const SkyLight *light, NightMode night);
static float adapted_exposure_at(float lux, NightMode night);
static void look_for(Eye *eye, const SkyLight *light, float seconds);

/* the owner's figure: about 20 s, here to within 5 % of the gap */
TEST(eye_gets_used_to_the_dark_in_twenty_seconds_and_never_overshoots) {
    const SkyLight lamp = grey_light(100), moon = grey_light(0.1f);
    Eye eye = eye_used_to(&lamp);
    const float gap = logf(1000);
    look_for(&eye, &moon, 5);
    CHECK((eye.adapted_ln_lux - logf(0.1f)) / gap > 0.4f);
    look_for(&eye, &moon, 15);
    CHECK_NEAR((eye.adapted_ln_lux - logf(0.1f)) / gap, 0.05f, 0.005f);
    look_for(&eye, &moon, 60);
    CHECK(eye.adapted_ln_lux >= logf(0.1f) - 1e-4f);
}

TEST(eye_gets_used_to_the_light_in_a_second) {
    const SkyLight moon = grey_light(0.1f), lamp = grey_light(100);
    Eye eye = eye_used_to(&moon);
    look_for(&eye, &lamp, 1);
    CHECK_NEAR((logf(100) - eye.adapted_ln_lux) / logf(1000), 0.05f, 0.005f);
}

/* 1000 times less light, half of it (in the logarithm) made up at once: sqrt(1000) = 31.6 darker */
TEST(stepping_into_the_dark_is_nearly_black_at_first_and_comes_up) {
    const SkyLight lamp = grey_light(100), moon = grey_light(0.1f);
    Eye eye = eye_used_to(&lamp);
    const float at_first = exposure_of(&eye, &moon, NIGHT_DARK);
    look_for(&eye, &moon, 40);
    CHECK_REL(exposure_of(&eye, &moon, NIGHT_DARK) / at_first, 31.6f, 0.03f);
}

TEST(adapted_eyes_still_see_noon_dusk_moon_and_starlight_ever_darker) {
    const float noon = adapted_exposure_at(NOON_LUX, NIGHT_DARK);
    const float dusk = adapted_exposure_at(3, NIGHT_DARK);
    const float moon = adapted_exposure_at(FULL_MOON_LUX, NIGHT_DARK);
    const float stars = adapted_exposure_at(MOONLESS_LUX, NIGHT_DARK);
    CHECK_NEAR(noon, 7.5f, 0.2f);
    CHECK_NEAR(moon, 1.06f, 0.03f);
    CHECK_NEAR(stars, 0.5f, 0.02f);
    CHECK(noon > dusk && dusk > moon);
}

/* half of the 18 e-folds from starlight to noon would be 8000 times too bright */
TEST(jump_from_night_to_noon_dazzles_for_a_moment_without_a_white_screen) {
    const SkyLight stars = grey_light(MOONLESS_LUX), noon = grey_light(NOON_LUX);
    Eye eye = eye_used_to(&stars);
    const float adapted = adapted_exposure_at(NOON_LUX, NIGHT_DARK);
    CHECK_REL(exposure_of(&eye, &noon, NIGHT_DARK) / adapted, 4, 1e-3f);
    look_for(&eye, &noon, 2);
    CHECK_REL(exposure_of(&eye, &noon, NIGHT_DARK), adapted, 0.05f);
}

/* 100 lux on faces turned to a sun on the horizon, none on level ground: 50 lux to the eye */
TEST(eye_measures_the_mean_light_and_passes_its_colour_on) {
    SkyLight low = grey_light(0);
    low.sun_dir = (Vec3){ 1, 0, 0 };
    low.sun_lux = 100;
    low.sun_rgb = rgbf_hue((Rgbf){ 4, 2, 1 });
    const Eye eye = eye_used_to(&low);
    CHECK_NEAR(eye.adapted_ln_lux, logf(50), 1e-4f);
    const GlrGrade grade = eye_grade(&eye, &low, NIGHT_DARK, VIEW_SIDE);
    CHECK_REL(grade.light.r / grade.light.b, 4, 1e-4f);
    CHECK_REL(grade.light.g / grade.light.b, 2, 1e-4f);
    CHECK_REL(grade.matter.r / grade.matter.g, 2.0f * 0.0075f / 0.0070f, 1e-3f);
}

/* the sky gives a fifth of the light, by day and by night: the eye sees the root of that */
TEST(shadow_is_lighter_to_the_eye_than_to_a_meter) {
    SkyLight day = grey_light(1000), night = grey_light(0.004f);
    day.sun_dir = night.moon_dir = (Vec3){ 1, 0, 0 };
    day.sun_rgb = night.moon_rgb = (Rgbf){ 1, 1, 1 };
    day.sun_lux = 8000; /* half of it on the mean surface */
    night.moon_lux = 0.032f;
    const Eye eye = { 0 };
    CHECK_NEAR(eye_grade(&eye, &day, NIGHT_DARK, VIEW_SIDE).shade.g, sqrtf(0.2f), 1e-3f);
    CHECK_NEAR(eye_grade(&eye, &night, NIGHT_DARK, VIEW_SIDE).shade.g, sqrtf(0.2f), 1e-3f);
}

TEST(readable_nights_have_a_floor_and_no_waiting) {
    const SkyLight noon = grey_light(NOON_LUX), stars = grey_light(MOONLESS_LUX);
    const Eye eye = eye_used_to(&noon);
    CHECK_NEAR(exposure_of(&eye, &stars, NIGHT_READABLE), 2, 1e-4f);
    CHECK_NEAR(eye_grade(&eye, &stars, NIGHT_READABLE, VIEW_SIDE).colour, 0.6f, 1e-6f);
    CHECK_REL(exposure_of(&eye, &noon, NIGHT_READABLE), adapted_exposure_at(NOON_LUX, NIGHT_DARK),
              1e-4f);
}

TEST(colours_are_whole_by_day_and_gone_by_starlight) {
    const SkyLight day = grey_light(10), moon = grey_light(FULL_MOON_LUX),
                   night = grey_light(0.005f);
    const Eye eye = { 0 };
    CHECK_NEAR(eye_grade(&eye, &day, NIGHT_DARK, VIEW_SIDE).colour, 1, 1e-6f);
    CHECK_NEAR(eye_grade(&eye, &night, NIGHT_DARK, VIEW_SIDE).colour, 0, 1e-6f);
    const float by_moon = eye_grade(&eye, &moon, NIGHT_DARK, VIEW_SIDE).colour;
    CHECK(by_moon > 0.1f && by_moon < 0.5f);
}

/* A whole evening at the game's own speed: the picture may only get darker, bar the last little
 * that the eye makes up once the light stops falling: 13 % of the light, one level of 255 on the
 * dark ground, over half a minute. */
TEST(moonless_evening_darkens_without_a_dip_or_a_jump) {
    SimClock clock;
    clock_init(&clock);
    clock_set_calendar(&clock, 172, 17 * CLOCK_HOUR_S);
    SkyLight light = sky_light_at(&clock);
    Eye eye = eye_used_to(&light);
    float before = exposure_of(&eye, &light, NIGHT_DARK), darkest = before, worst_step = 0;
    while (clock.day_s < 23 * CLOCK_HOUR_S) {
        clock_step(&clock);
        light = sky_light_at(&clock);
        eye_step(&eye, &light, STEP_S);
        const float now = exposure_of(&eye, &light, NIGHT_DARK);
        worst_step = fmaxf(worst_step, fabsf(now / before - 1));
        darkest = fminf(darkest, now);
        before = now;
    }
    CHECK(worst_step < 0.002f);
    CHECK(before < 1.15f * darkest);
    CHECK_NEAR(before, 0.5f, 0.02f);
}

/* adapted, at noon: a closed sky takes almost half of the brightness and leaves the colours */
TEST(closed_sky_makes_the_day_dull) {
    const SkyLight clear = sky_light_from((Vec3){ 0, 0, 1 }, (Vec3){ 0, 0, -1 }, 0);
    const SkyLight covered = sky_light_under_clouds(&clear, 1);
    const Eye eye = eye_used_to(&clear), used = eye_used_to(&covered);
    const GlrGrade sunny = eye_grade(&eye, &clear, NIGHT_DARK, VIEW_TOPDOWN);
    const GlrGrade dull = eye_grade(&used, &covered, NIGHT_DARK, VIEW_TOPDOWN);
    const float part = rgbf_luminance(dull.light) / rgbf_luminance(sunny.light);
    CHECK(part > 0.45f && part < 0.7f);
    CHECK_NEAR(sunny.colour, 1.0, 0.0);
    CHECK_NEAR(dull.colour, 1.0, 0.0);
}

/* the same faint light, with clouds and without: dark enough as it is */
TEST(closed_sky_dulls_nothing_at_night) {
    const SkyLight clear = grey_light(MOONLESS_LUX);
    SkyLight covered = clear;
    covered.cloud_cover = 1;
    const Eye eye = eye_used_to(&clear);
    CHECK_REL(exposure_of(&eye, &covered, NIGHT_DARK), exposure_of(&eye, &clear, NIGHT_DARK), 0.01);
}

TEST(empty_cells_are_sky_from_the_side_and_ground_from_above) {
    SkyLight light = grey_light(NOON_LUX);
    light.sky_rgb = rgbf_hue((Rgbf){ 0.5f, 1, 2 });
    const Eye eye = eye_used_to(&light);
    const GlrGrade side = eye_grade(&eye, &light, NIGHT_DARK, VIEW_SIDE);
    const GlrGrade above = eye_grade(&eye, &light, NIGHT_DARK, VIEW_TOPDOWN);
    CHECK_REL(side.air.b / side.air.r, 1, 1e-4f);         /* the colour is in SkyAir */
    CHECK_NEAR(rgbf_luminance(side.air), 0.090f, 0.003f); /* darker than any drawn surface */
    CHECK_NEAR(above.air.r, above.matter.r, 0);
    CHECK_NEAR(above.air.b, above.matter.b, 0);
    CHECK(side.air.b > side.matter.b);
}

/* out of a lit lane the dark is darker at first and comes up in seconds; a jump does not blind */
TEST(eye_from_the_lamps_takes_a_moment_to_see_in_the_dark) {
    LampEye eye = { 0 };
    lamp_eye_look(&eye, 0.8f, 5);
    CHECK_NEAR(eye.blind, 0, 0);
    float now_s = 5, before = 9;
    for (int32_t i = 0; i < 12 * 60; i++) {
        now_s += STEP_S;
        lamp_eye_look(&eye, 0, now_s);
        CHECK(eye.blind < before);
        if (i == 0) {
            CHECK(eye.blind > 1.5f);
        } else if (i == 60) {
            CHECK(eye.blind > 0.6f);
        }
        before = eye.blind;
    }
    CHECK(eye.blind < 0.1f);
    lamp_eye_look(&eye, 0.8f, now_s + STEP_S);
    CHECK(eye.blind < -0.2f); /* and dazzled for a moment on the way back */
    lamp_eye_look(&eye, 0, now_s + 60);
    CHECK_NEAR(eye.blind, 0, 0);
}

static SkyLight grey_light(float lux) {
    const Rgbf grey = { 1, 1, 1 };
    return (SkyLight){ .sky_lux = lux, .sky_rgb = grey, .sun_rgb = grey, .moon_rgb = grey };
}

static float exposure_of(const Eye *eye, const SkyLight *light, NightMode night) {
    return rgbf_luminance(eye_grade(eye, light, night, VIEW_SIDE).light);
}

static float adapted_exposure_at(float lux, NightMode night) {
    const SkyLight light = grey_light(lux);
    const Eye eye = eye_used_to(&light);
    return exposure_of(&eye, &light, night);
}

static void look_for(Eye *eye, const SkyLight *light, float seconds) {
    const int32_t steps = (int32_t)lroundf(seconds / STEP_S);
    for (int32_t i = 0; i < steps; i++) {
        eye_step(eye, light, STEP_S);
    }
}
