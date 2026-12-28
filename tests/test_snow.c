/* snow: that it lies as the weather brings it, goes first where the sun is, stays off what is under
 * a roof, and that her prints fill again */
#include "check.h"

#include <stdlib.h>

#include "bamboo_snow.h"
#include "snow.h"

#define COLD_C -3.0f
#define MIDDLE { 32, 32 }
#define DAY_OF_YEAR 25
#define HOUR_STEPS 3600

typedef struct {
    Snow snow;
    Atmosphere air;
    SkyLight sky;
    Terrain terrain;
    Rain rain;
    Village village; /* none */
    Fires fires;     /* none */
    SimClock clock;
    SnowAround around;
} Yard;

static bool yard_setup(Yard *fixture);
static void yard_teardown(Yard *fixture);
static void hours(Yard *yard, int32_t count);

FIXTURE(Yard, yard_setup, yard_teardown)

/* 2 mm of water an hour, 84 kg/m3 at -3 C: 2.4 cm an hour, less what settles */
TEST_F(Yard, it_grows_with_what_falls) {
    fixture->air.rain_rate_mm_h = 2;
    hours(fixture, 4);
    const float deep_m = snow_open_depth_m(&fixture->snow, 1);
    CHECK_NEAR(fixture->snow.lying_mm[0], 8, 0.05);
    CHECK(deep_m > 0.08f && deep_m < 0.096f);
}

TEST_F(Yard, warm_rain_leaves_none) {
    fixture->air.rain_rate_mm_h = 2;
    fixture->air.temp_c = 6;
    hours(fixture, 2);
    CHECK(!snow_lies(&fixture->snow));
}

TEST_F(Yard, the_sun_takes_it_first_where_it_reaches) {
    fixture->air.rain_rate_mm_h = 2;
    hours(fixture, 3);
    fixture->air.rain_rate_mm_h = 0;
    fixture->air.temp_c = 1;
    fixture->sky.sun_lux = 80000;
    fixture->sky.sun_dir = (Vec3){ 0, -0.8f, 0.6f };
    hours(fixture, 3);
    const float *lying_mm = fixture->snow.lying_mm;
    for (int32_t i = 1; i < SNOW_SUNS; i++) {
        CHECK(lying_mm[i] < lying_mm[i - 1]);
    }
    hours(fixture, 3);
    CHECK_NEAR(lying_mm[SNOW_SUNS - 1], 0, 0);
    CHECK(lying_mm[0] > 1);
}

TEST_F(Yard, a_roof_keeps_it_off_and_shades_what_is_north_of_it) {
    const RainCover roof = { MIDDLE, { 3, 3 }, 3, 0.2f, { 0, 0 }, false, RAIN_ON_ROOF, 0 };
    CHECK(rain_add_cover(&fixture->rain, &roof));
    fixture->air.rain_rate_mm_h = 2;
    hours(fixture, 3);
    CHECK_NEAR(snow_depth_m(&fixture->snow, &fixture->terrain, (Vec2)MIDDLE), 0, 0);
    fixture->air.rain_rate_mm_h = 0;
    fixture->sky.sun_lux = 80000;
    fixture->sky.sun_dir = (Vec3){ 0, -0.8f, 0.6f };
    fixture->air.temp_c = 0;
    hours(fixture, 2);
    fixture->snow.drifted = 0;
    CHECK(snow_depth_m(&fixture->snow, &fixture->terrain, (Vec2){ 32, 36.5f }) >
          1.2f * snow_depth_m(&fixture->snow, &fixture->terrain, (Vec2){ 32, 27 }));
}

TEST_F(Yard, no_snow_falls_through_the_ridge_of_two_slopes) {
    for (int32_t side = -1; side <= 1; side += 2) {
        const Vec2 at = { 32, 32.25f + 2 * (float)side }; /* they meet at the middle of a cell */
        const RainCover slope = { at, { 3, 2 }, 3, 0.2f, { 0, 0 }, false, RAIN_ON_ROOF, 0 };
        CHECK(rain_add_cover(&fixture->rain, &slope));
    }
    fixture->air.rain_rate_mm_h = 2;
    hours(fixture, 1);
    CHECK_NEAR(snow_depth_m(&fixture->snow, &fixture->terrain, (Vec2){ 32, 32.25f }), 0, 0);
}

TEST_F(Yard, a_foot_leaves_one_print_that_fills_again) {
    fixture->air.rain_rate_mm_h = 2;
    hours(fixture, 4);
    HeroGait gait = { .build = &HER_BUILD };
    gait.foot[SIDE_LEFT].planted = true;
    gait.foot[SIDE_LEFT].sole = (Vec3){ 32, 32, 0 };
    for (int32_t i = 0; i < 10; i++) {
        snow_tread(&fixture->snow, &fixture->terrain, &gait, 1);
    }
    CHECK_INT(fixture->snow.trodden, 1);
    const SnowPrint *print = &fixture->snow.prints[0];
    const float deep_m = snow_print_deep_m(&fixture->snow, print);
    CHECK(deep_m > 0.04f);
    hours(fixture, 1);
    CHECK_NEAR(snow_print_deep_m(&fixture->snow, print), deep_m - 2 / 84.1f, 0.001);
    hours(fixture, 6);
    CHECK_NEAR(snow_print_deep_m(&fixture->snow, print), 0, 0);
}

/* weather that is held cold has its snow at once, any other held one has none */
TEST_F(Yard, held_snow_lies_from_the_start) {
    fixture->air.is_held = fixture->air.holds_cold = true;
    snow_settle(&fixture->snow);
    snow_step(&fixture->snow, &fixture->around);
    CHECK(snow_open_depth_m(&fixture->snow, 1) > 0.1f);
    fixture->air.holds_cold = false;
    snow_settle(&fixture->snow);
    snow_step(&fixture->snow, &fixture->around);
    CHECK(!snow_lies(&fixture->snow));
}

/* the real weather: played hour by hour or leapt to, a winter day has nearly the same snow */
TEST(snow_of_a_winter_does_not_care_how_its_days_went_by) {
    Yard *yard = calloc(1, sizeof *yard);
    CHECK(yard != NULL && yard_setup(yard));
    const double from = 366 + 10, to = from + 40;
    atmosphere_init(&yard->air, &(AtmosphereConfig){ 7, 1 }, from);
    snow_settle(&yard->snow);
    float most_mm = 0;
    for (double day = from; day < to; day += 0.02) {
        clock_set_calendar(&yard->clock, 1, day * CLOCK_DAY_S);
        yard->clock.year = CLOCK_START_YEAR;
        clock_set_calendar(&yard->clock, 1, day * CLOCK_DAY_S);
        atmosphere_step(&yard->air, clock_calendar_day(&yard->clock), 0);
        const SkyLight clear = sky_light_at(&yard->clock);
        yard->sky = sky_light_under_clouds(&clear, yard->air.cloud_cover);
        snow_step(&yard->snow, &yard->around);
        most_mm = fmaxf(most_mm, yard->snow.lying_mm[0]);
    }
    const float played_mm = yard->snow.lying_mm[0];
    snow_settle(&yard->snow);
    snow_step(&yard->snow, &yard->around);
    CHECK(most_mm > 1);
    CHECK_NEAR(yard->snow.lying_mm[0], played_mm, 0.1f * most_mm);
    yard_teardown(yard);
    free(yard);
}

static bool yard_setup(Yard *yard) {
    clock_init(&yard->clock);
    clock_set_calendar(&yard->clock, DAY_OF_YEAR, CLOCK_NOON_S);
    yard->air.temp_c = COLD_C;
    yard->around = (SnowAround){ &yard->air,  &yard->sky,     &yard->terrain,
                                 &yard->rain, &yard->village, &yard->fires,
                                 &yard->clock };
    yard->snow.calendar_day = 0;
    if (!terrain_init(&yard->terrain, 65, 65) || !snow_init(&yard->snow)) {
        return false;
    }
    yard->air.is_held = true; /* nothing lies from before */
    snow_step(&yard->snow, &yard->around);
    yard->air.is_held = false;
    return true;
}

static void yard_teardown(Yard *yard) {
    snow_shutdown(&yard->snow);
    terrain_shutdown(&yard->terrain);
}

static void hours(Yard *yard, int32_t count) {
    for (int32_t i = 0; i < count * HOUR_STEPS; i++) {
        clock_step(&yard->clock);
        snow_step(&yard->snow, &yard->around);
    }
}

/* a culm of the grove bows under what falls on it, throws it off and stands up again */
TEST(a_bamboo_bows_under_snow_and_springs_up) {
    BambooCulm culm = { .height_m = 9, .radius_m = 0.04f, .leaf_from = 0.4f, .seed = 5 };
    float lean_x = 0.1f, lean_y = 0, rate_x = 0, rate_y = 0;
    const float rest_x = 0.1f, spring = bamboo_beam(9, 0.04f, 0.4f).spring_per_s2;
    int32_t first[2] = { 0, 1 };
    float springs[1] = { spring };
    Bamboo bamboo = { .count = 1, .tiles_x = 1, .tiles_y = 1, .first = first, .culms = &culm };
    bamboo.lean_x = &lean_x, bamboo.lean_y = &lean_y;
    bamboo.rate_x = &rate_x, bamboo.rate_y = &rate_y;
    bamboo.spring = springs;
    BambooSnow on;
    CHECK(bamboo_snow_init(&on));
    const Snow snow = { .rate_mm_h = 40, .lying_mm = { 0.1f, 0.1f, 0.1f, 0.1f } };
    float most = 0;
    for (int32_t i = 0; i < 6000 && on.dumped == 0; i++) {
        rate_x += (spring * (rest_x - lean_x) - 0.4f * sqrtf(spring) * rate_x) * SIM_DT_S;
        lean_x += rate_x * SIM_DT_S;
        bamboo_snow_step(&on, &bamboo, &snow, 1.0f / 3600, SIM_DT_S);
        most = fmaxf(most, lean_x);
    }
    CHECK_INT(on.dumped, 1);
    CHECK(most > 1.25f * rest_x);
    CHECK(on.load[0] < 0.1f);
    bamboo_snow_shutdown(&on);
}
