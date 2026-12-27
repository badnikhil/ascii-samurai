/* rain: that it is the rain of the measurements (sizes, speeds, millimetres), that the wind slants
 * it, that roofs keep it off, and what is under it as she walks */
#include <math.h>
#include <string.h>

#include "check.h"

#include "rain.h"
#include "rain_fixture.h"
#include "scene.h"

#define BIN_MM 0.5
#define BINS_PER_MM 2
#define BINS 12
#define HISTOGRAM_STEPS 6000
#define DEGREES 57.29578

static double lean_deg(Vec3 mps, float yaw_rad, float per_ahead, float per_high);
static double flux_share(double slope, double from_mm, double to_mm);
static double speed_of(double d_mm);
static int32_t low_drops(const Rain *rain);

FIXTURE(Yard, yard_setup, yard_teardown)

/* Gunn and Kinzer 1949, measured; the fit is within 3 % of them from 0.6 to 5 mm */
TEST(drops_fall_as_fast_as_measured) {
    static const double MEASURED[][2] = { { 0.6, 2.47 }, { 1, 4.03 }, { 2, 6.49 },
                                          { 3, 8.06 },   { 4, 8.83 }, { 5, 9.09 } };
    for (size_t i = 0; i < sizeof MEASURED / sizeof MEASURED[0]; i++) {
        CHECK_REL(rain_fall_mps((float)MEASURED[i][0]), MEASURED[i][1], 0.03);
    }
}

/* L = 4.1 R^-0.21, worked out by hand */
TEST(harder_rain_has_larger_drops) {
    CHECK_NEAR(rain_slope_per_mm(1), 4.1, 1e-4);
    CHECK_NEAR(rain_slope_per_mm(10), 2.528, 0.002);
    CHECK_NEAR(rain_slope_per_mm(50), 1.803, 0.002);
}

/* 1 mm at 4 m/s only just does not */
TEST(only_drops_over_a_millimetre_burst) {
    CHECK(!rain_has_crown(0.8f, rain_fall_mps(0.8f)));
    CHECK(!rain_has_crown(1.0f, 4.0f));
    CHECK(rain_has_crown(2.0f, rain_fall_mps(2.0f)));
    CHECK(!rain_has_crown(2.0f, 1.0f));
}

TEST_F(Yard, drops_that_land_have_the_sizes_of_marshall_and_palmer) {
    static const double RATES[] = { 1, 10, 50 };
    for (size_t k = 0; k < sizeof RATES / sizeof RATES[0]; k++) {
        double bins[BINS + 1] = { 0 }, all = 0;
        Rain *rain = &fixture->rain;
        rain_init(rain, SEED);
        fixture->air.rain_rate_mm_h = (float)RATES[k];
        step_n(fixture, rain, SETTLE_STEPS);
        for (int32_t i = 0; i < HISTOGRAM_STEPS; i++) {
            uint32_t from = rain->landed;
            step_n(fixture, rain, 1);
            for (; from != rain->landed; from++, all++) {
                bins[(int32_t)(rain->landings[from % RAIN_LANDINGS].diameter_mm * BINS_PER_MM)]++;
            }
        }
        const double slope = 4.1 * pow(RATES[k], -0.21);
        for (int32_t i = 1; i < BINS; i++) {
            const double share =
                flux_share(slope, i * BIN_MM, (i + 1) * BIN_MM) / flux_share(slope, 0.5, 6);
            if (share * all > 5000) { /* else chance alone is 5 % off */
                CHECK_REL(bins[i] / all, share, 0.05);
            }
        }
    }
}

/* the water of the drops, each of which stands for RAIN_THINNED, in a gauge as wide as the box */
TEST_F(Yard, millimetres_come_down_as_the_weather_says) {
    fixture->air.rain_rate_mm_h = 10;
    Rain *rain = &fixture->rain;
    step_n(fixture, rain, SETTLE_STEPS);
    double water_mm3 = 0; /* of the drops that stand for all */
    for (int32_t i = 0; i < HISTOGRAM_STEPS; i++) {
        uint32_t from = rain->landed;
        step_n(fixture, rain, 1);
        for (; from != rain->landed; from++) {
            const double d = rain->landings[from % RAIN_LANDINGS].diameter_mm;
            water_mm3 += 3.14159265 / 6 * d * d * d;
        }
    }
    const double mm = water_mm3 * (double)RAIN_THINNED / (20.48 * 20.48 * 1e6);
    CHECK_REL(mm / (HISTOGRAM_STEPS / 60.0) * 3600, 10, 0.05);
}

TEST_F(Yard, light_rain_steady_rain_and_downpour_have_more_and_more_drops) {
    static const float RATES[] = { 1, 4, 20 };
    int32_t before = 0;
    for (size_t i = 0; i < sizeof RATES / sizeof RATES[0]; i++) {
        fixture->air.rain_rate_mm_h = RATES[i];
        rain_settle(&fixture->rain);
        step_n(fixture, &fixture->rain, SETTLE_STEPS);
        CHECK(fixture->rain.count > before + before / 2);
        before = fixture->rain.count;
    }
    CHECK(before <= RAIN_DROPS_MAX);
}

/* 0.38 r / sqrt(r^2 + 1.65^2) with r = 5 / 8.0: 7.7 degrees */
TEST_F(Yard, drop_of_3_mm_leans_a_little_in_a_wind_of_5) {
    set_wind(fixture, 5);
    fixture->air.rain_rate_mm_h = 50;
    step_n(fixture, &fixture->rain, SETTLE_STEPS);
    const Rain *rain = &fixture->rain;
    int32_t seen = 0;
    for (int32_t i = 0; i < rain->count; i++) {
        if (rain->z_m[i] > 7.5f && fabsf(rain->diameter_mm[i] - 3) < 0.2f) {
            CHECK_NEAR(atan2(rain->east_mps[i], rain->fall_mps[i]) * DEGREES, 7.7, 0.5);
            seen++;
        }
    }
    CHECK(seen > 5);
}

/* seen from the usual camera, from the near one, from above and from the side: each drop comes down
 * on the picture, from whatever side the wind blows */
TEST_F(Yard, rain_reads_as_falling_in_every_wind_and_view) {
    static const struct {
        float mps;
        double least_deg, most_deg; /* the middling drop, with the wind across the usual camera */
    } WINDS[] = { { 2.5f, 7, 14 }, { 9, 18, 28 }, { 20, 24, 32 } };
    for (size_t w = 0; w < sizeof WINDS / sizeof WINDS[0]; w++) {
        Rain *rain = &fixture->rain;
        set_wind(fixture, WINDS[w].mps);
        fixture->air.rain_rate_mm_h = 4;
        step_n(fixture, rain, 5 * SETTLE_STEPS);
        double worst = 0;
        for (int32_t i = 0; i < rain->count; i++) {
            const Vec3 mps = { rain->east_mps[i], rain->north_mps[i], -rain->fall_mps[i] };
            for (int32_t turn = 0; turn < 24; turn++) {
                const float yaw = (float)turn * PI_F / 12;
                worst = fmax(worst, lean_deg(mps, yaw, 0.743f, 0.669f)); /* 48 degrees down */
                worst = fmax(worst, lean_deg(mps, yaw, 0.669f, 0.743f));
                worst = fmax(worst, lean_deg(mps, yaw, 1, 0.7f));
                worst = fmax(worst, lean_deg(mps, yaw, 0, 1));
            }
        }
        CHECK(worst < 40);
        const double across = atan2(rain->slant.x, 0.669) * DEGREES;
        CHECK(across > WINDS[w].least_deg && across < WINDS[w].most_deg);
    }
}

/* near the ground there is less wind, and a drop has its slant from above for a while */
TEST_F(Yard, small_drops_follow_the_wind_down_sooner_than_large_ones) {
    set_wind(fixture, 10);
    fixture->air.rain_rate_mm_h = 20;
    step_n(fixture, &fixture->rain, 6 * SETTLE_STEPS);
    const Rain *rain = &fixture->rain;
    double small = 0, large = 0, smalls = 0, larges = 0;
    for (int32_t i = 0; i < rain->count; i++) {
        if (rain->z_m[i] < 1) {
            if (rain->diameter_mm[i] < 0.6f) {
                small += (double)rain->east_mps[i], smalls++;
            } else if (rain->diameter_mm[i] > 2) {
                large += (double)rain->east_mps[i], larges++;
            }
        }
    }
    REQUIRE(smalls > 10 && larges > 5);
    CHECK(small / smalls < large / larges - 0.5);
    CHECK(large / larges < 10);
}

TEST_F(Yard, rain_is_thicker_in_some_places_and_right_on_average) {
    fixture->air.rain_rate_mm_h = 10;
    step_n(fixture, &fixture->rain, 1);
    double sum = 0, least = 1000, most = 0;
    int32_t places = 0;
    for (float seconds = 0; seconds < 3000; seconds += 30) { /* one box is only a few curtains */
        fixture->rain.drift_m.x = seconds * 6;
        for (float x = -9; x <= 9; x += 2, places++) {
            const double rate = rain_rate_at(
                &fixture->rain, vec2_add(fixture->around.centre_m, (Vec2){ x, x * 0.5f }));
            sum += rate;
            least = fmin(least, rate);
            most = fmax(most, rate);
        }
    }
    CHECK_REL(sum / places, 10, 0.06);
    CHECK(most > 4 * least);
}

TEST_F(Yard, rate_is_unknown_and_0_outside_the_box) {
    fixture->air.rain_rate_mm_h = 10;
    step_n(fixture, &fixture->rain, 1);
    const Vec2 at = fixture->around.centre_m;
    CHECK(rain_rate_at(&fixture->rain, (Vec2){ at.x + 9, at.y }) > 0);
    CHECK_NEAR(rain_rate_at(&fixture->rain, (Vec2){ at.x + 11, at.y }), 0, 0);
}

TEST_F(Yard, dry_weather_and_frost_bring_no_drops) {
    const uint32_t hash = rain_hash(&fixture->rain);
    step_n(fixture, &fixture->rain, SETTLE_STEPS);
    CHECK_INT(rain_hash(&fixture->rain), hash);
    CHECK_NEAR(rain_rate_at(&fixture->rain, fixture->around.centre_m), 0, 0);
    fixture->air.rain_rate_mm_h = 10;
    fixture->air.temp_c = 0;
    step_n(fixture, &fixture->rain, SETTLE_STEPS);
    CHECK_INT(fixture->rain.count, 0);
    fixture->air.temp_c = 1.25f; /* sleet: half of it */
    step_n(fixture, &fixture->rain, 1);
    CHECK_NEAR(fixture->rain.rate_mm_h, 5, 1e-4);
}

/* the smallest ones fall at 2 m/s: 9 m take them 5 s */
TEST_F(Yard, last_drops_come_down_when_it_stops) {
    fixture->air.rain_rate_mm_h = 10;
    step_n(fixture, &fixture->rain, SETTLE_STEPS);
    fixture->air.rain_rate_mm_h = 0;
    step_n(fixture, &fixture->rain, 30);
    CHECK(fixture->rain.count > 0);
    step_n(fixture, &fixture->rain, 6 * 60);
    CHECK_INT(fixture->rain.count, 0);
}

TEST_F(Yard, rain_that_begins_comes_from_above_and_one_that_was_there_is_everywhere) {
    fixture->air.rain_rate_mm_h = 10;
    step_n(fixture, &fixture->rain, 20);
    float lowest_m = 100;
    for (int32_t i = 0; i < fixture->rain.count; i++) {
        lowest_m = fminf(lowest_m, fixture->rain.z_m[i]);
    }
    CHECK(fixture->rain.count > 0);
    CHECK(fixture->rain.count < 1500); /* an eighth: they come one after the other */
    CHECK(lowest_m > 5.5f);            /* the fastest have gone 3 m in 0.33 s */
    CHECK_INT(fixture->rain.landed, 0);
    rain_settle(&fixture->rain);
    step_n(fixture, &fixture->rain, 5);
    CHECK(fixture->rain.landed > 0);
}

TEST_F(Yard, landing_says_where_when_and_on_what) {
    fixture->air.rain_rate_mm_h = 10;
    fixture->terrain.sea_level_m = 1;
    step_n(fixture, &fixture->rain, SETTLE_STEPS);
    REQUIRE(fixture->rain.landed > 0);
    const RainLanding *last = &fixture->rain.landings[(fixture->rain.landed - 1) % RAIN_LANDINGS];
    CHECK_INT(last->surface, RAIN_ON_WATER);
    CHECK_NEAR(last->at.z, 1, 1e-6);
    CHECK(fixture->rain.step - last->step < 10);
}

/* walking in whole cells with only the new ones looked at gives the same as looking at all */
TEST_F(Yard, ground_under_the_rain_is_right_wherever_she_has_walked) {
    terrain_add_hill(&fixture->terrain, (Vec2){ 70, 66 }, 3, 9);
    const RainCover roof = flat_roof();
    const SurfaceProps stone = { 0 };
    const Shape post = shape_post((Vec3){ 72, 62, 0 }, 0.8f, 4);
    REQUIRE(colliders_add(&fixture->colliders, &post, &stone) != COLLIDER_NONE);
    REQUIRE(rain_add_cover(&fixture->rain, &roof) && rain_add_cover(&fixture->other, &roof));
    fixture->air.rain_rate_mm_h = 1;
    for (int32_t i = 0; i < 60; i++) {
        step_n(fixture, &fixture->rain, 1);
        fixture->around.centre_m.x += i < 40 ? 0.35f : -0.5f;
        fixture->around.centre_m.y -= i < 30 ? 0.27f : -0.4f;
    }
    step_n(fixture, &fixture->rain, 1);
    step_n(fixture, &fixture->other, 1);
    CHECK_INT(memcmp(fixture->rain.floor_m, fixture->other.floor_m, sizeof fixture->rain.floor_m),
              0);
    CHECK_INT(memcmp(fixture->rain.cover_m, fixture->other.cover_m, sizeof fixture->rain.cover_m),
              0);
    const ColliderId second =
        colliders_add(&fixture->colliders,
                      &(Shape){ .at = fixture->around.centre_m, .radius_m = 1, .z1 = 5 }, &stone);
    REQUIRE(second != COLLIDER_NONE);
    step_n(fixture, &fixture->rain, 1);
    const int32_t ix = floor_to_i32(fixture->around.centre_m.x / RAIN_CELL_M) % RAIN_CELLS;
    const int32_t iy = floor_to_i32(fixture->around.centre_m.y / RAIN_CELL_M) % RAIN_CELLS;
    CHECK_NEAR(fixture->rain.floor_m[ix + iy * RAIN_CELLS], 5, 0);
}

TEST_F(Yard, drops_stay_in_the_box_round_her) {
    set_wind(fixture, 15);
    fixture->air.rain_rate_mm_h = 4;
    for (int32_t i = 0; i < 200; i++) {
        fixture->around.centre_m.x += 0.1f;
        step_n(fixture, &fixture->rain, 1);
    }
    const Vec2 at = fixture->around.centre_m;
    for (int32_t i = 0; i < fixture->rain.count; i++) {
        CHECK(fabsf(fixture->rain.x_m[i] - at.x) < 0.5f * RAIN_BOX_M + 1);
        CHECK(fabsf(fixture->rain.y_m[i] - at.y) < 0.5f * RAIN_BOX_M + 1);
    }
    CHECK_REL(fixture->rain.count,
              rain_drops_per_m3(4) * RAIN_BOX_M * RAIN_BOX_M * RAIN_HIGH_M / RAIN_THINNED, 0.02);
}

TEST_F(Yard, same_seed_gives_the_same_drops) {
    set_wind(fixture, 7);
    fixture->air.rain_rate_mm_h = 10;
    step_n(fixture, &fixture->rain, SETTLE_STEPS);
    step_n(fixture, &fixture->other, SETTLE_STEPS);
    CHECK_INT(rain_hash(&fixture->rain), rain_hash(&fixture->other));
    CHECK_GOLDEN("two_seconds_of_10_mm_h", rain_hash(&fixture->rain));
    rain_init(&fixture->other, SEED + 1);
    step_n(fixture, &fixture->other, SETTLE_STEPS);
    CHECK(rain_hash(&fixture->rain) != rain_hash(&fixture->other));
}

/* set by --rain, another hour, another place: in the next step it rains everywhere round her */
TEST(air_is_full_of_drops_at_once_when_the_weather_or_her_place_is_set) {
    static Scene scene;
    REQUIRE(scene_init(&scene, &(SceneConfig){ .def = scene_find("meadow"),
                                               .sim = { .seed = SEED },
                                               .cells_per_metre = 16 }));
    const Input still = input_neutral();
    const Rain *rain = &scene.sim.rain;
    scene_hold_rain(&scene, 4);
    scene_step(&scene, &still);
    const int32_t all = rain->count;
    CHECK(all > 1000);
    CHECK(low_drops(rain) > all / 4);
    sim_place_hero(&scene.sim, (Vec2){ 20, 20 });
    scene_step(&scene, &still);
    CHECK(low_drops(rain) > all / 4);
    CHECK_NEAR(rain->x_m[0], 20, 11);
    scene_shutdown(&scene);
}

TEST_F(Yard, air_is_full_at_once_when_she_is_put_on_a_height) {
    terrain_add_hill(&fixture->terrain, (Vec2){ 100, 100 }, 40, 60);
    fixture->around.centre_m = (Vec2){ 20, 20 };
    fixture->air.rain_rate_mm_h = 4;
    step_n(fixture, &fixture->rain, SETTLE_STEPS);
    const int32_t all = fixture->rain.count;
    fixture->around.centre_m = (Vec2){ 100, 100 };
    step_n(fixture, &fixture->rain, 1);
    CHECK(fixture->rain.base_m > 20);
    CHECK_REL(fixture->rain.count, all, 0.4);
    CHECK(low_drops(&fixture->rain) > all / 4);
}

/* from upright on a picture on which a metre ahead rises so much, and a metre up so much */
static double lean_deg(Vec3 mps, float yaw_rad, float per_ahead, float per_high) {
    const double ahead = (double)(mps.x * cosf(yaw_rad) + mps.y * sinf(yaw_rad));
    const double across = (double)(mps.x * sinf(yaw_rad) - mps.y * cosf(yaw_rad));
    const double up = ahead * (double)per_ahead + (double)(mps.z * per_high);
    return atan2(fabs(across), -up) * DEGREES;
}

/* the drops between two sizes that pass a level, by adding up small slices of them */
static double flux_share(double slope, double from_mm, double to_mm) {
    const int32_t slices = 2000;
    const double wide = (to_mm - from_mm) / slices;
    double sum = 0;
    for (int32_t i = 0; i < slices; i++) {
        const double d_mm = from_mm + (i + 0.5) * wide;
        sum += exp(-slope * d_mm) * speed_of(d_mm) * wide;
    }
    return sum;
}

static double speed_of(double d_mm) {
    return 9.65 - 10.3 * exp(-0.6 * d_mm);
}

static int32_t low_drops(const Rain *rain) {
    int32_t low = 0;
    for (int32_t i = 0; i < rain->count; i++) {
        low += rain->z_m[i] < rain->base_m + 0.5f * RAIN_HIGH_M;
    }
    return low;
}
