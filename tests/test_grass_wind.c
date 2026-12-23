#include "check.h"

#include <float.h>
#include <math.h>
#include <stdio.h>

#include "grass_fixture.h"
#include "grass_wind.h"

#define SEED 21
#define PI 3.14159265358979
#define DEG (180 / PI)
#define LOG_333 5.80914299 /* ln(10 m / 0.03 m): the log law from short grass up to 10 m */
#define SHARE_50_CM (2.81341072 / LOG_333)
#define SHARE_90_CM (3.40119738 / LOG_333)
#define SHARE_10_CM (1.20397280 / LOG_333)

/* neither starts at the world's corner, and the active rect overhangs the lawn on every side */
static const GroundRect LAWN = { 128, 96, 192, 144 };
static const GroundRect FIELD = { 32, 16, 320, 304 };
static const Vec2 FOCUS = { 40.0f, 30.0f };
static const GroundCell PROBE = { 163, 121 };
static const Vec2 HELD = { 0, 0 }; /* the mean is held, what the weather asks for has no say */

typedef struct {
    SimClock clock;
    GroundGrid grid;
    Grass grass;
    WindField wind;
} Lawn;

typedef Lawn Field;

static bool lawn_setup(Lawn *fixture);
static bool field_setup(Field *fixture);
static void lawn_teardown(Lawn *fixture);
static bool start(Lawn *lawn, GroundRect extent);
static void blow_evenly(Lawn *lawn, Vec2 at_10_m_mps);
static void still_eddies(Lawn *lawn);
static void step(Lawn *lawn, int32_t steps);
static double air(const Lawn *lawn, GroundCell cell);
static Vec2 target(const Lawn *lawn, GroundCell cell);
static double swing_at(Lawn *lawn, double times_own_frequency);
static double lag_s(const float *up, const float *down, int32_t count, int32_t max_steps);

FIXTURE(Lawn, lawn_setup, lawn_teardown)
FIXTURE(Field, field_setup, lawn_teardown)

/* the lean that a wind holds */

/* atan((U / 5)^2) up to 5 m/s and atan((U / 5)^1.3) above */
TEST(lean_follows_the_drag_of_a_blade_that_folds_in_strong_wind) {
    for (double mps = 0.25; mps < 18; mps += 0.25) {
        const double r = mps / 5, tangent = pow(r, r < 1 ? 2 : 1.3);
        CHECK_NEAR((double)grass_wind_lean_rad((float)(r * r)) * DEG, atan(tangent) * DEG, 1.6);
    }
}

TEST(no_wind_holds_a_tuft_in_the_ground) {
    float before = 0;
    for (float drag = 0; drag < 1e6f; drag = drag * 1.5f + 0.01f) {
        const float lean = grass_wind_lean_rad(drag);
        CHECK(lean >= before && lean < GRASS_MAX_LEAN_RAD);
        before = lean;
    }
}

/* the eddies blow here: it is the mean over the lawn that is known */
TEST_F(Lawn, steady_5_mps_at_the_tips_holds_grass_at_45_degrees) {
    blow_evenly(fixture, (Vec2){ (float)(5 / SHARE_50_CM), 0 });
    step(fixture, 300);
    double sum = 0;
    for (int32_t ix = LAWN.ix0; ix < LAWN.ix1; ix++) {
        for (int32_t iy = LAWN.iy0; iy < LAWN.iy1; iy++) {
            sum += (double)grass_sway_at(&fixture->grass, (GroundCell){ ix, iy }).lean_rad.x;
        }
    }
    CHECK_NEAR(sum / (64 * 48) * DEG, 45, 3);
}

TEST_F(Lawn, grass_leans_the_way_the_wind_blows) {
    static const Vec2 WINDS[] = { { -3, 5 }, { 6, 1 }, { -2, -7 }, { 4, -4 } };
    for (int32_t i = 0; i < 4; i++) {
        blow_evenly(fixture, WINDS[i]);
        step(fixture, 300);
        const Vec2 lean = grass_sway_at(&fixture->grass, PROBE).lean_rad;
        const double off =
            atan2((double)lean.y, (double)lean.x) - atan2((double)WINDS[i].y, (double)WINDS[i].x);
        CHECK_NEAR(remainder(off, 2 * PI) * DEG, 0, 1);
    }
}

/* 8 m/s at 10 m are 4.68 m/s at 0.9 m and 1.66 m/s at 0.1 m */
TEST_F(Lawn, tall_grass_leans_further_than_short_turf_in_the_same_wind) {
    static const uint8_t LENGTHS_CM[] = { 90, 10 };
    static const double SHARES[] = { SHARE_90_CM, SHARE_10_CM };
    still_eddies(fixture);
    blow_evenly(fixture, (Vec2){ 8, 0 });
    for (int32_t i = 0; i < 2; i++) {
        plant_evenly(&fixture->grass, LENGTHS_CM[i], LENGTHS_CM[i]);
        step(fixture, 600);
        CHECK_NEAR(air(fixture, PROBE), 8 * SHARES[i], 1e-3);
        const double r = 8 * SHARES[i] / 5;
        const double lean = (double)grass_sway_at(&fixture->grass, PROBE).lean_rad.x;
        CHECK_NEAR(lean * DEG, atan(r * r) * DEG, 1.6);
    }
}

/* half as long and just as thick: the drag ratio of its own wind is an eighth */
TEST_F(Lawn, cut_grass_is_stiffer_than_grown_grass_of_its_length) {
    still_eddies(fixture);
    blow_evenly(fixture, (Vec2){ 10, 0 });
    plant_evenly(&fixture->grass, 25, 50);
    grass_step_wind(&fixture->grass, &fixture->wind);
    const double r = 10 * (2.12026354 / LOG_333) / 5; /* ln(0.25 / 0.03) */
    CHECK_NEAR((double)target(fixture, PROBE).x * DEG, atan(r * r / 8) * DEG, 0.6);
}

TEST_F(Lawn, still_air_leaves_grass_upright_and_at_rest) {
    blow_evenly(fixture, (Vec2){ 6, -2 });
    step(fixture, 60);
    CHECK(grass_sway_at(&fixture->grass, PROBE).lean_rad.x > 0.05f);
    blow_evenly(fixture, (Vec2){ 0, 0 });
    step(fixture, 900);
    const GrassSway sway = grass_sway_at(&fixture->grass, PROBE);
    CHECK_NEAR(vec2_len(sway.lean_rad), 0, 0);
    CHECK_NEAR(vec2_len(sway.rate_rad_s), 0, 0);
}

TEST_F(Lawn, bare_cells_stay_as_they_are) {
    plant_evenly(&fixture->grass, 0, 0);
    blow_evenly(fixture, (Vec2){ 9, 9 });
    step(fixture, 30);
    CHECK_NEAR(vec2_len(target(fixture, PROBE)), 0, 0);
    CHECK_NEAR(vec2_len(grass_sway_at(&fixture->grass, PROBE).lean_rad), 0, 0);
}

/* the answer to gusts */

/* the damping of 3 m/s at the tip is 0.30 + 0.04 * 3 */
TEST_F(Lawn, wind_that_sets_in_at_once_makes_grass_overshoot_by_its_damping) {
    still_eddies(fixture);
    blow_evenly(fixture, (Vec2){ (float)(3 / SHARE_50_CM), 0 });
    float furthest = 0;
    for (int32_t i = 0; i < 120; i++) {
        step(fixture, 1);
        furthest = fmaxf(furthest, grass_sway_at(&fixture->grass, PROBE).lean_rad.x);
    }
    const double held = (double)target(fixture, PROBE).x;
    CHECK_NEAR((double)furthest / held - 1, exp(-PI * 0.42 / sqrt(1 - 0.42 * 0.42)), 0.01);
}

/* A wind that swells and sinks a little: how far the grass swings against how far the wind alone
 * would lean it. Driven at r times its own frequency, 1 / |1 - r^2 + 2 i z r| with z = 0.42. */
TEST_F(Lawn, gusts_at_its_own_frequency_swing_grass_most) {
    static const double TIMES[] = { 0.1, 0.5, 0.8, 1, 1.5, 3 };
    still_eddies(fixture);
    for (int32_t i = 0; i < 6; i++) {
        const double r = TIMES[i], in_step = 1 - r * r, behind = 2 * 0.42 * r;
        CHECK_REL(swing_at(fixture, r), 1 / sqrt(in_step * in_step + behind * behind), 0.05);
    }
}

/* Two tufts 10 m apart along the wind: the lean of the one downwind is the other's, later. The
 * gusts and the eddies drift at the mean of 8 m/s, the rarer fronts at 1.2 times that. */
TEST_F(Field, waves_cross_the_meadow_at_the_speed_of_the_gusts) {
    enum { STEPS = 90 * 60 };
    static float up[STEPS], down[STEPS];
    wind_init(&fixture->wind, SEED, FOCUS, HELD);
    wind_set_mean(&fixture->wind, (Vec2){ 8, 0 });
    const GroundCell downwind = { PROBE.ix + 40, PROBE.iy };
    const int32_t steps = test_part(STEPS);
    for (int32_t i = 0; i < steps; i++) {
        wind_step(&fixture->wind, FOCUS, HELD, SIM_DT_S);
        step(fixture, 1);
        up[i] = grass_sway_at(&fixture->grass, PROBE).lean_rad.x;
        down[i] = grass_sway_at(&fixture->grass, downwind).lean_rad.x;
    }
    const double speed_mps = 10 / lag_s(up, down, steps, 3 * 60);
    printf("    waves in the grass at %.2f m/s in a wind of 8 m/s (gusts 8, fronts 9.6)\n",
           speed_mps);
    CHECK_NEAR(speed_mps, 8, 0.8);
}

/* which wind a tuft feels */

TEST_F(Field, tuft_feels_the_wind_over_its_own_cell) {
    wind_init(&fixture->wind, SEED, FOCUS, HELD);
    wind_set_mean(&fixture->wind, (Vec2){ 5, -9 });
    wind_step(&fixture->wind, FOCUS, HELD, 0);
    still_eddies(fixture);
    grass_step_wind(&fixture->grass, &fixture->wind);
    const GroundRect rect = ground_clip(&fixture->grid, fixture->grass.sway_rect);
    double furthest_off = 0;
    for (int32_t iy = rect.iy0; iy < rect.iy1; iy++) {
        for (int32_t ix = rect.ix0; ix < rect.ix1; ix++) {
            const Vec2 at = ground_cell_centre((GroundCell){ ix, iy });
            const double there = (double)vec2_len(wind_at_ref(&fixture->wind, at.x, at.y));
            const double felt = air(fixture, (GroundCell){ ix, iy }) / SHARE_50_CM;
            furthest_off = fmax(furthest_off, fabs(felt - there));
        }
    }
    CHECK(furthest_off < 0.05); /* m/s; a cell further on the wind is up to 0.6 another */
}

/* taller by more than 5 cm, and upwind */
TEST_F(Lawn, taller_neighbour_upwind_takes_two_fifths_of_the_wind) {
    static const struct {
        Vec2 wind;
        double share; /* with the tall tuft to the west */
    } CASES[] = { { { 6, 0 }, 0.6 }, { { -6, 0 }, 1 }, { { 0, 6 }, 1 }, { { 5, 5 }, 0.8 } };
    Grass *grass = &fixture->grass;
    const int32_t probe = ground_index(&fixture->grid, PROBE.ix, PROBE.iy);
    still_eddies(fixture);
    grass->length_cm[probe - 1] = 56;
    for (int32_t i = 0; i < 4; i++) {
        blow_evenly(fixture, CASES[i].wind);
        grass_step_wind(grass, &fixture->wind);
        const double free_mps = (double)vec2_len(CASES[i].wind) * SHARE_50_CM;
        CHECK_NEAR(air(fixture, PROBE) / free_mps, CASES[i].share, 1e-3);
    }
    grass->length_cm[probe - 1] = 55;
    blow_evenly(fixture, CASES[0].wind);
    grass_step_wind(grass, &fixture->wind);
    CHECK_NEAR(air(fixture, PROBE) / (6 * SHARE_50_CM), 1, 1e-3);
}

TEST_F(Lawn, taller_neighbour_to_the_north_shelters_from_a_north_wind) {
    Grass *grass = &fixture->grass;
    still_eddies(fixture);
    grass->length_cm[ground_index(&fixture->grid, PROBE.ix, PROBE.iy + 1)] = 90;
    blow_evenly(fixture, (Vec2){ 0, -6 });
    grass_step_wind(grass, &fixture->wind);
    CHECK_NEAR(air(fixture, PROBE) / (6 * SHARE_50_CM), 0.6, 1e-3);
    CHECK_NEAR(air(fixture, (GroundCell){ PROBE.ix, PROBE.iy + 2 }) / (6 * SHARE_50_CM), 1, 1e-3);
}

/* the lawn ends there: the cell beyond it is no neighbour, whatever lies there in memory */
TEST_F(Lawn, tuft_at_the_edge_of_the_ground_has_the_whole_wind) {
    static const Vec2 WINDS[] = { { 6, 0 }, { -6, 0 }, { 0, 6 }, { 0, -6 } };
    static const GroundCell EDGES[] = { { 128, 110 }, { 191, 110 }, { 150, 96 }, { 150, 143 } };
    Grass *grass = &fixture->grass;
    still_eddies(fixture);
    grass->length_cm[ground_index(&fixture->grid, 191, 109)] = 90; /* before (128, 110) */
    grass->length_cm[ground_index(&fixture->grid, 128, 111)] = 90; /* after (191, 110) */
    for (int32_t i = 0; i < 4; i++) {
        blow_evenly(fixture, WINDS[i]);
        grass_step_wind(grass, &fixture->wind);
        CHECK_NEAR(air(fixture, EDGES[i]) / (6 * SHARE_50_CM), 1, 1e-3);
    }
}

/* the eddies */

TEST_F(Lawn, eddies_are_nothing_on_average_and_differ_by_a_tenth_of_the_wind) {
    const GrassEddies *eddies = fixture->grass.eddies;
    double sum = 0, squares = 0, beside = 0;
    for (int32_t i = 0; i < 64 * 64; i++) {
        const double here = (double)eddies->at[i / 64][i % 64];
        sum += here;
        squares += here * here;
        beside += here * (double)eddies->at[i / 64][(i + 1) % 64];
    }
    CHECK_NEAR(sum / 4096, 0, 0.1);
    CHECK_NEAR(sqrt(squares / 4096), 1, 0.05);
    CHECK_NEAR(beside / squares, 4.0 / 6, 0.06); /* of 1-2-1 weights moved by one */
    blow_evenly(fixture, (Vec2){ 6, 0 });
    grass_step_wind(&fixture->grass, &fixture->wind);
    const double extra = air(fixture, PROBE) / (6 * SHARE_50_CM) - 1;
    CHECK_NEAR(extra, 0.1 * (double)eddies->at[PROBE.iy % 64][PROBE.ix % 64], 1e-3);
}

/* all of the 64 m that are awake, though the pattern is only 16 m wide */
TEST_F(Field, eddies_shake_every_tuft_of_a_row) {
    blow_evenly(fixture, (Vec2){ 6, 0 });
    grass_step_wind(&fixture->grass, &fixture->wind);
    const GrassEddies *eddies = fixture->grass.eddies;
    const GroundRect rect = fixture->grass.sway_rect;
    for (int32_t ix = rect.ix0; ix < rect.ix1; ix++) {
        const double extra = air(fixture, (GroundCell){ ix, PROBE.iy }) / (6 * SHARE_50_CM) - 1;
        CHECK_NEAR(extra, 0.1 * (double)eddies->at[PROBE.iy % 64][ix % 64], 1e-3);
    }
}

/* 4.25 m east and 1.5 m south of where it was: 17 cells and 6 */
TEST_F(Lawn, eddies_drift_with_the_air) {
    const GroundCell there = { PROBE.ix + 17, PROBE.iy - 6 };
    blow_evenly(fixture, (Vec2){ 6, 0 });
    grass_step_wind(&fixture->grass, &fixture->wind);
    const double before = air(fixture, PROBE);
    CHECK(fabs(before - air(fixture, there)) > 0.01);
    fixture->wind.drift_x_m += 4.25;
    fixture->wind.drift_y_m -= 1.5;
    grass_step_wind(&fixture->grass, &fixture->wind);
    CHECK_NEAR(air(fixture, there), before, 1e-4);
    fixture->wind.drift_x_m += 0.125; /* half a cell further each way: between four cells */
    fixture->wind.drift_y_m -= 0.125;
    grass_step_wind(&fixture->grass, &fixture->wind);
    const GrassEddies *eddies = fixture->grass.eddies;
    double sum = 0;
    for (int32_t i = 0; i < 4; i++) {
        sum += (double)eddies->at[PROBE.iy % 64 + i / 2][PROBE.ix % 64 - i % 2];
    }
    CHECK_NEAR(air(fixture, there) / (6 * SHARE_50_CM) - 1, 0.1 * sum / 4, 1e-3);
}

/* the order of a step */

TEST_F(Lawn, wind_writes_over_what_bodies_did_to_the_target_in_the_step_before) {
    blow_evenly(fixture, (Vec2){ 6, 0 });
    grass_step_wind(&fixture->grass, &fixture->wind);
    const Vec2 of_the_wind = target(fixture, PROBE);
    grass_set_target(&fixture->grass, (Vec2){ -1, 1 });
    grass_step_wind(&fixture->grass, &fixture->wind);
    CHECK_NEAR(target(fixture, PROBE).x, of_the_wind.x, 0);
    CHECK_NEAR(target(fixture, PROBE).y, of_the_wind.y, 0);
}

TEST_F(Field, wind_reaches_a_tuft_in_the_step_in_which_its_ground_wakes) {
    const GroundCell newly_awake = { 295, 121 };
    CHECK(!ground_rect_contains(fixture->grass.sway_rect, newly_awake));
    blow_evenly(fixture, (Vec2){ 6, 0 });
    ground_step(&fixture->grid, (Vec2){ FOCUS.x + 8, FOCUS.y }, &fixture->clock);
    grass_step_wind(&fixture->grass, &fixture->wind);
    REQUIRE(ground_rect_contains(fixture->grass.sway_rect, newly_awake));
    CHECK(target(fixture, newly_awake).x > 0.05f);
}

TEST_F(Field, grass_after_two_seconds_of_gusts_is_the_recorded_one) {
    wind_init(&fixture->wind, SEED, FOCUS, HELD);
    wind_set_mean(&fixture->wind, (Vec2){ 7, 3 });
    for (int32_t i = 0; i < 120; i++) {
        wind_step(&fixture->wind, FOCUS, HELD, SIM_DT_S);
        step(fixture, 1);
    }
    CHECK_GOLDEN("two_seconds_of_gusts", grass_hash(&fixture->grass));
}

static bool lawn_setup(Lawn *fixture) {
    return start(fixture, LAWN);
}

static bool field_setup(Field *fixture) {
    return start(fixture, FIELD);
}

static void lawn_teardown(Lawn *fixture) {
    grass_shutdown(&fixture->grass);
    ground_shutdown(&fixture->grid);
}

/* uncut grass of 50 cm everywhere, in still air */
static bool start(Lawn *lawn, GroundRect extent) {
    clock_init(&lawn->clock);
    if (!ground_init(&lawn->grid, extent, &lawn->clock) ||
        !grass_init(&lawn->grass, &lawn->grid, SEED)) {
        return false;
    }
    plant_evenly(&lawn->grass, 50, 50);
    lawn->grass.is_sown = true;
    ground_step(&lawn->grid, FOCUS, &lawn->clock);
    wind_init(&lawn->wind, SEED, FOCUS, HELD);
    blow_evenly(lawn, (Vec2){ 0, 0 });
    step(lawn, 1);
    return true;
}

/* The same wind everywhere, which the field never has. Control values that are all alike are the
 * wind itself: this is the one use of them outside wind.c. */
static void blow_evenly(Lawn *lawn, Vec2 at_10_m_mps) {
    lawn->wind.mean_mps = at_10_m_mps;
    for (int32_t i = 0; i < WIND_NODES * WIND_NODES; i++) {
        lawn->wind.spline_u[i] = at_10_m_mps.x;
        lawn->wind.spline_v[i] = at_10_m_mps.y;
    }
}

static void still_eddies(Lawn *lawn) {
    *lawn->grass.eddies = (GrassEddies){ 0 };
}

static void step(Lawn *lawn, int32_t steps) {
    for (int32_t i = 0; i < steps; i++) {
        grass_step_wind(&lawn->grass, &lawn->wind);
        grass_step(&lawn->grass, SIM_DT_S);
    }
}

static double air(const Lawn *lawn, GroundCell cell) {
    return (double)lawn->grass.air_mps[grass_sway_index(&lawn->grass, cell)];
}

static Vec2 target(const Lawn *lawn, GroundCell cell) {
    const int32_t i = grass_sway_index(&lawn->grass, cell);
    return (Vec2){ lawn->grass.target_x[i], lawn->grass.target_y[i] };
}

/* the swing of the probe over the swing of its target, once both repeat */
static double swing_at(Lawn *lawn, double times_own_frequency) {
    const double own_rad_s = 2 * PI * 0.8 / 0.5; /* GRASS_SWAY_MPS over the length */
    const double phase = own_rad_s * times_own_frequency / 60;
    const int32_t settle = 300, swings = (int32_t)ceil(2 * 2 * PI / phase);
    float least = FLT_MAX, most = -FLT_MAX, least_held = FLT_MAX, most_held = -FLT_MAX;
    for (int32_t i = 0; i < settle + swings; i++) {
        const double mps = 3 * (1 + 0.05 * sin(i * phase)) / SHARE_50_CM;
        blow_evenly(lawn, (Vec2){ (float)mps, 0 });
        step(lawn, 1);
        if (i >= settle) {
            const float lean = grass_sway_at(&lawn->grass, PROBE).lean_rad.x;
            const float held = target(lawn, PROBE).x;
            least = fminf(least, lean);
            most = fmaxf(most, lean);
            least_held = fminf(least_held, held);
            most_held = fmaxf(most_held, held);
        }
    }
    return (double)(most - least) / (double)(most_held - least_held);
}

/* by how much `down` is best moved back to fall on `up` */
static double lag_s(const float *up, const float *down, int32_t count, int32_t max_steps) {
    double best = -DBL_MAX;
    int32_t best_lag = 0;
    double mean_up = 0, mean_down = 0;
    for (int32_t i = 0; i < count; i++) {
        mean_up += (double)up[i] / count;
        mean_down += (double)down[i] / count;
    }
    for (int32_t lag = 1; lag < max_steps; lag++) {
        double sum = 0;
        for (int32_t i = 0; i + lag < count; i++) {
            sum += ((double)up[i] - mean_up) * ((double)down[i + lag] - mean_down);
        }
        sum /= count - lag;
        if (sum > best) {
            best = sum;
            best_lag = lag;
        }
    }
    return best_lag / 60.0;
}
