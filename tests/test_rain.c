/* rain: that it is the rain of the measurements (sizes, speeds, millimetres), that the wind slants
 * it, that roofs keep it off, and what is under it as she walks */
#include "check.h"

#include <math.h>
#include <string.h>

#include "clock.h"
#include "lane_set.h"
#include "rain.h"
#include "scene.h"

#define SEED 7u
#define POSTS 128
#define SETTLE_STEPS 120
#define WARM_C 20.0f
#define BIN_MM 0.5
#define BINS_PER_MM 2
#define BINS 12
#define HISTOGRAM_STEPS 6000
#define DEGREES 57.29578

typedef struct {
    Rain rain, other;
    Atmosphere air;
    WindField wind;
    Terrain terrain;
    Colliders colliders;
    RainAround around;
} Yard;

typedef struct {
    int32_t ground, solid, roof, leaves, ground_in;
} Counted;

static bool yard_setup(Yard *fixture);
static void yard_teardown(Yard *fixture);
static void step_n(Yard *yard, Rain *rain, int32_t steps);
static void set_wind(Yard *yard, float east_mps);
static double lean_deg(Vec3 mps, float yaw_rad, float per_ahead, float per_high);
static double flux_share(double slope, double from_mm, double to_mm);
static double speed_of(double d_mm);
static Counted count_landings(const Rain *rain, Vec2 low, Vec2 high);
static RainCover flat_roof(void);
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

TEST_F(Yard, nothing_falls_under_a_roof_and_wind_moves_the_dry_patch) {
    const RainCover roof = flat_roof();
    const Vec2 low = { roof.at.x - 1.8f, roof.at.y - 1.8f };
    const Vec2 high = { roof.at.x + 1.8f, roof.at.y + 1.8f };
    Rain *rain = &fixture->rain;
    REQUIRE(rain_add_cover(rain, &roof));
    fixture->air.rain_rate_mm_h = 10;
    step_n(fixture, rain, 2 * SETTLE_STEPS);
    CHECK_INT(count_landings(rain, low, high).ground_in, 0);
    CHECK(count_landings(rain, low, high).roof > 5);
    CHECK_NEAR(rain_rate_at(rain, roof.at), 0, 0);
    CHECK(rain_rate_at(rain, (Vec2){ roof.at.x + 3, roof.at.y }) > 1);

    set_wind(fixture, 5);
    step_n(fixture, rain, 3 * SETTLE_STEPS);
    CHECK(count_landings(rain, low, high).ground_in > 0);
    /* a drop of 1.45 mm (half the water is in larger ones) falls at 5.3 m/s, the wind is 5 * 0.83:
     * 0.38 * 0.783 / sqrt(0.783^2 + 1.65^2) = 0.163, 0.5 m farther east when it is 3 m lower */
    CHECK_NEAR(rain->slant.x, 0.163, 0.003);
    CHECK_NEAR(rain_rate_at(rain, (Vec2){ roof.at.x + 2.3f, roof.at.y }), 0, 0);
    CHECK(rain_rate_at(rain, (Vec2){ roof.at.x - 1.9f, roof.at.y }) > 1);
    CHECK(rain_rate_at(rain, (Vec2){ roof.at.x + 2.9f, roof.at.y }) > 1);
}

/* a sloping roof, no wind: what it catches comes down in a row before its lower edge */
TEST_F(Yard, roof_drips_from_its_lower_edge_what_it_has_caught) {
    RainCover roof = flat_roof();
    roof.rise.y = 0.5f;
    Rain *rain = &fixture->rain;
    REQUIRE(rain_add_cover(rain, &roof));
    fixture->air.rain_rate_mm_h = 20;
    double caught_mm3 = 0, dripped_mm3 = 0;
    for (int32_t i = 0; i < 1200; i++) {
        uint32_t from = rain->landed;
        step_n(fixture, rain, 1);
        for (; from != rain->landed; from++) {
            const RainLanding *landing = &rain->landings[from % RAIN_LANDINGS];
            const double d = landing->diameter_mm;
            if (landing->surface == RAIN_ON_ROOF) {
                caught_mm3 += d * d * d;
            } else if (landing->diameter_mm == 5) {
                dripped_mm3 += d * d * d;
                CHECK_NEAR(landing->at.y, roof.at.y - 2, 0.35);
                CHECK_NEAR(landing->at.x, roof.at.x, 2.01);
            }
        }
    }
    CHECK(caught_mm3 > 2000);
    CHECK_REL(dripped_mm3, caught_mm3, 0.15); /* the last ones hang or are on their way */
}

/* she stands 9 m west of the middle of a roof of 4 m, then 11 m: the box ends 10.2 m from her */
TEST_F(Yard, eaves_drip_nowhere_but_at_the_roof) {
    RainCover roof = flat_roof();
    roof.rise.y = 0.5f;
    Rain *rain = &fixture->rain;
    REQUIRE(rain_add_cover(rain, &roof));
    fixture->air.rain_rate_mm_h = 20;
    set_wind(fixture, 6);
    int32_t dripped = 0;
    for (int32_t i = 0; i < 1500; i++) {
        fixture->around.centre_m = (Vec2){ roof.at.x - (i < 900 ? 9.0f : 11.0f), roof.at.y };
        uint32_t from = rain->landed;
        step_n(fixture, rain, 1);
        for (; from != rain->landed; from++) {
            const RainLanding *landing = &rain->landings[from % RAIN_LANDINGS];
            if (landing->diameter_mm == 5) {
                CHECK_NEAR(landing->at.x, roof.at.x, 2.01 + 0.8);
                dripped++;
            }
        }
    }
    CHECK(dripped > 20);
}

/* a shelf of 2 cm, thinner than a step of the fall */
TEST_F(Yard, thin_cover_lets_nothing_through) {
    RainCover shelf = flat_roof();
    shelf.thick_m = 0.02f;
    Rain *rain = &fixture->rain;
    REQUIRE(rain_add_cover(rain, &shelf));
    fixture->air.rain_rate_mm_h = 20;
    step_n(fixture, rain, 5 * SETTLE_STEPS);
    const Vec2 low = { shelf.at.x - 1.8f, shelf.at.y - 1.8f };
    CHECK_INT(count_landings(rain, low, (Vec2){ low.x + 3.6f, low.y + 3.6f }).ground_in, 0);
    CHECK_NEAR(rain_rate_at(rain, shelf.at), 0, 0);
}

/* a pillar 4 m high: its windward side is hit all the way up, not only its top */
TEST_F(Yard, drops_that_the_wind_drives_against_a_side_land_on_the_side) {
    const Shape pillar = shape_post((Vec3){ 66, 64, 0 }, 1, 4);
    const SurfaceProps stone = { 0 };
    Rain *rain = &fixture->rain;
    REQUIRE(colliders_add(&fixture->colliders, &pillar, &stone) != COLLIDER_NONE);
    set_wind(fixture, 15);
    fixture->air.rain_rate_mm_h = 20;
    step_n(fixture, rain, 10 * SETTLE_STEPS);
    int32_t low = 0, high = 0;
    for (uint32_t i = 0; i < rain->landed && i < RAIN_LANDINGS; i++) {
        const RainLanding *landing = &rain->landings[i];
        low += landing->surface == RAIN_ON_SOLID && landing->at.z < 2;
        high += landing->surface == RAIN_ON_SOLID && landing->at.z == 4;
    }
    CHECK(low > 0);
    CHECK(high > low);
}

TEST_F(Yard, hash_sees_what_hangs_on_a_roof_and_the_slant) {
    const RainCover roof = flat_roof();
    REQUIRE(rain_add_cover(&fixture->rain, &roof));
    const uint32_t before = rain_hash(&fixture->rain);
    fixture->rain.covers[0].held_mm3 = 1;
    const uint32_t wet = rain_hash(&fixture->rain);
    CHECK(wet != before);
    fixture->rain.slant.y = 0.1f;
    CHECK(rain_hash(&fixture->rain) != wet);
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

TEST_F(Yard, full_list_of_covers_takes_no_more) {
    const RainCover roof = flat_roof();
    for (int32_t i = 0; i < RAIN_COVERS_MAX; i++) {
        CHECK(rain_add_cover(&fixture->rain, &roof));
    }
    CHECK(!rain_add_cover(&fixture->rain, &roof));
    CHECK_INT(fixture->rain.cover_count, RAIN_COVERS_MAX);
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

TEST(in_the_lane_the_house_and_the_pine_keep_the_rain_off) {
    static Scene scene;
    REQUIRE(scene_init(&scene, &(SceneConfig){ .def = scene_find("lane"),
                                               .sim = { .seed = SEED },
                                               .cells_per_metre = 16 }));
    scene_hold_rain(&scene, 20);
    wind_set_mean(&scene.sim.wind, (Vec2){ 0, 0 });
    const Input still = input_neutral();
    for (int32_t i = 0; i < 600; i++) {
        scene_step(&scene, &still);
    }
    const Vec2 lane = LANE_AT_M;
    const Counted under_eaves =
        count_landings(&scene.sim.rain, (Vec2){ lane.x - 6, lane.y + LANE_HOUSE_SOUTH_M - 0.3f },
                       (Vec2){ lane.x + 1.2f, lane.y + LANE_HOUSE_NORTH_M + 0.3f });
    CHECK(under_eaves.roof > 50);
    CHECK(under_eaves.leaves > 5);
    CHECK_INT(under_eaves.ground_in, 0);
    int32_t inside = 0; /* behind the edge of the eaves and below the roof */
    for (int32_t i = 0; i < scene.sim.rain.count; i++) {
        const float x = scene.sim.rain.x_m[i] - lane.x, y = scene.sim.rain.y_m[i] - lane.y;
        inside += x > LANE_HOUSE_WEST_M && x < LANE_HOUSE_EAST_M && y > 2.5f && y < 7 &&
                  scene.sim.rain.z_m[i] < 2.5f;
    }
    CHECK_INT(inside, 0);
    CHECK(rain_rate_at(&scene.sim.rain, lane) > 0);
    CHECK_NEAR(rain_rate_at(&scene.sim.rain, (Vec2){ lane.x + 4.7f, lane.y + 0.7f }), 0, 0);
    scene_shutdown(&scene);
}

static bool yard_setup(Yard *fixture) {
    rain_init(&fixture->rain, SEED);
    rain_init(&fixture->other, SEED);
    fixture->air.temp_c = WARM_C;
    fixture->around = (RainAround){ .air = &fixture->air,
                                    .wind = &fixture->wind,
                                    .terrain = &fixture->terrain,
                                    .colliders = &fixture->colliders,
                                    .centre_m = { 64, 64 } };
    return terrain_init(&fixture->terrain, POSTS, POSTS) && colliders_init(&fixture->colliders, 16);
}

static void yard_teardown(Yard *fixture) {
    colliders_shutdown(&fixture->colliders);
    terrain_shutdown(&fixture->terrain);
}

static void step_n(Yard *yard, Rain *rain, int32_t steps) {
    for (int32_t i = 0; i < steps; i++) {
        yard->around.step++;
        rain_step(rain, &yard->around, SIM_DT_S);
    }
}

/* the same everywhere, without gusts */
static void set_wind(Yard *yard, float east_mps) {
    for (int32_t i = 0; i < WIND_NODES * WIND_NODES; i++) {
        yard->wind.spline_u[i] = east_mps;
    }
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

/* ground_in: those of the ground inside the rectangle */
static Counted count_landings(const Rain *rain, Vec2 low, Vec2 high) {
    Counted count = { 0 };
    for (uint32_t i = 0; i < rain->landed && i < RAIN_LANDINGS; i++) {
        const RainLanding *landing = &rain->landings[i];
        const bool is_in = landing->at.x > low.x && landing->at.x < high.x &&
                           landing->at.y > low.y && landing->at.y < high.y;
        count.ground += landing->surface == RAIN_ON_GROUND;
        count.solid += landing->surface == RAIN_ON_SOLID;
        count.roof += landing->surface == RAIN_ON_ROOF;
        count.leaves += landing->surface == RAIN_ON_LEAVES;
        count.ground_in += landing->surface == RAIN_ON_GROUND && is_in;
    }
    return count;
}

/* 4 m by 4 m, 3 m high */
static RainCover flat_roof(void) {
    return (RainCover){ { 66, 65 }, { 2, 2 }, 3.2f, 0.2f, { 0, 0 }, false, RAIN_ON_ROOF, 0 };
}

static int32_t low_drops(const Rain *rain) {
    int32_t low = 0;
    for (int32_t i = 0; i < rain->count; i++) {
        low += rain->z_m[i] < rain->base_m + 0.5f * RAIN_HIGH_M;
    }
    return low;
}
