#include "check.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "clock.h"
#include "fnv.h"
#include "stats.h"
#include "wind.h"

#define SEED 11u
#define TEN_MINUTES_S 600
#define LOG_LAW_INTENSITY 0.17214 /* 1 / ln(10 / 0.03) */
#define WARM_UP_S 60.0f           /* the first fronts have to reach the probes */

static const Vec2 CENTRE_M = { 37.0f, 91.0f }; /* nothing here is on a node */
static const Vec2 ZERO = { 0, 0 };

typedef struct {
    WindField wind, twin; /* the same seed, mean and place */
} Winds;

typedef struct {
    Moments along, across;
    Correlation both;
} Gusts;

static bool winds_setup(Winds *fixture);
static void winds_teardown(Winds *fixture);
static void start_held(WindField *wind, uint32_t seed, Vec2 mean_mps);
static void step_for(WindField *wind, float seconds, float dt_s);
static void add_probes(const WindField *wind, Gusts *gusts);
static double pattern_correlation(const WindField *before, const WindField *after, int32_t cols,
                                  int32_t rows);
static void copy_without_fronts(Winds *winds);
static float front_push_at(const Winds *winds, float x_m);
static float strongest_push(const Winds *winds);
static uint32_t field_hash(const WindField *wind);
static bool hash_moved(const WindField *wind, uint32_t *last_hash);

FIXTURE(Winds, winds_setup, winds_teardown)

/* ---- against the theory of the surface layer ---- */

/* A 10-minute mean of real wind itself scatters by 2 % at 8 m/s, so several are averaged. */
TEST(time_mean_and_intensity_are_what_was_asked_for) {
    const Vec2 mean_mps = { -6.4f, 4.8f }; /* 8 m/s */
    Gusts gusts = { 0 };
    for (uint32_t seed = 1; seed <= 3; seed++) {
        WindField wind;
        start_held(&wind, seed, mean_mps);
        step_for(&wind, WARM_UP_S, 1);
        for (int32_t second = 0; second < TEN_MINUTES_S; second++) {
            wind_step(&wind, CENTRE_M, 0, 1);
            add_probes(&wind, &gusts);
        }
    }
    CHECK_REL(moments_mean(&gusts.along), 8.0, 0.03);
    CHECK_NEAR(moments_mean(&gusts.across), 0.0, 0.03 * 8);
    CHECK_REL(sqrt(moments_variance(&gusts.along)) / 8, LOG_LAW_INTENSITY, 0.15);
    CHECK_REL(sqrt(moments_variance(&gusts.across)) / 8, LOG_LAW_INTENSITY * 1.9 / 2.4, 0.15);
    CHECK_NEAR(correlation_r(&gusts.both), 0.0, 0.1); /* they are independent */
}

/* Where in a cell of the grid a point lies must not matter: these are fractions of a cell from a
 * node (east, north). */
#define PLACES 4
static const Vec2 PLACE[PLACES] = { { 0, 0 }, { 0.5f, 0 }, { 0.5f, 0.5f }, { 0.25f, 0.25f } };

static Vec2 wind_at_place(const WindField *wind, int32_t place, int32_t probe) {
    float cells_x = (float)(wind->first_ix + 28 + 12 * probe) + PLACE[place].x;
    float cells_y = (float)(wind->first_iy + 52 - 12 * probe) + PLACE[place].y;
    return wind_at_ref(wind, cells_x * WIND_CELL_M, cells_y * WIND_CELL_M);
}

/* how hard it shakes: a thing with a natural frequency feels the change of the wind */
TEST(wind_shakes_as_hard_everywhere_in_a_cell) {
    double change_squared[PLACES] = { 0 };
    for (uint32_t seed = 1; seed <= 4; seed++) {
        WindField wind;
        Vec2 last[PLACES][3];
        start_held(&wind, seed, (Vec2){ 5.6f, 5.7f });
        for (int32_t step = 0; step < 300; step++) {
            wind_step(&wind, CENTRE_M, 0, 0.05f);
            for (int32_t i = 0; i < PLACES * 3; i++) {
                Vec2 now = wind_at_place(&wind, i / 3, i % 3), *before = &last[i / 3][i % 3];
                Vec2 change = vec2_sub(now, *before);
                change_squared[i / 3] += step > 0 ? (double)vec2_dot(change, change) : 0;
                *before = now;
            }
        }
    }
    double least = change_squared[0], most = change_squared[0];
    for (int32_t place = 1; place < PLACES; place++) {
        least = fmin(least, change_squared[place]);
        most = fmax(most, change_squared[place]);
    }
    printf("    hardest against softest place in a cell: %.3f\n", sqrt(most / least));
    CHECK(sqrt(most / least) < 1.1);
}

/* Kaimal et al. (1972), f S(f) / u*^2 with n = f z / U, in bands of an octave. Along the wind the
 * fronts put more than that around 0.15 Hz, so only the slope is held to theory there. */
#define SPECTRUM_DT_S 0.2f
#define SPECTRUM_SAMPLES 512
#define SPECTRUM_PIECES 2
#define SPECTRUM_SEEDS 3
#define SPECTRUM_PROBES 3
#define SPECTRUM_BANDS 4       /* 0.1 .. 0.2 .. 0.4 .. 0.8 .. 1.6 Hz */
#define SPECTRUM_FREQUENCIES 8 /* in each band */

typedef struct {
    double along[SPECTRUM_BANDS], across[SPECTRUM_BANDS]; /* f S(f), (m/s)^2 */
} Spectrum;

typedef struct { /* what one probe saw */
    float along[SPECTRUM_SAMPLES], across[SPECTRUM_SAMPLES];
} Series;

static double power_at(const float *series, double hz) {
    double re = 0, im = 0;
    for (int32_t i = 0; i < SPECTRUM_SAMPLES; i++) {
        double window = 0.5 - 0.5 * cos((double)TAU_F * i / SPECTRUM_SAMPLES);
        double angle = (double)TAU_F * hz * i * (double)SPECTRUM_DT_S;
        re += window * (double)series[i] * cos(angle);
        im += window * (double)series[i] * sin(angle);
    }
    double hann_power = 0.375 * SPECTRUM_SAMPLES;
    return 2 * (re * re + im * im) * (double)SPECTRUM_DT_S / hann_power;
}

static void add_spectrum(Spectrum *sum, const Series *series) {
    const double weight =
        1.0 / (SPECTRUM_FREQUENCIES * SPECTRUM_SEEDS * SPECTRUM_PIECES * SPECTRUM_PROBES);
    for (int32_t i = 0; i < SPECTRUM_BANDS * SPECTRUM_FREQUENCIES; i++) {
        double hz = 0.1 * pow(2, (i + 0.5) / SPECTRUM_FREQUENCIES);
        sum->along[i / SPECTRUM_FREQUENCIES] += weight * hz * power_at(series->along, hz);
        sum->across[i / SPECTRUM_FREQUENCIES] += weight * hz * power_at(series->across, hz);
    }
}

/* at 10 m/s, aslant: along the noise's own lattice a probe would see one lane of it */
static void measure_spectra(Spectrum sum[PLACES]) {
    static Series series[PLACES][SPECTRUM_PROBES];
    const Vec2 heading = { 0.6f, 0.8f };
    for (uint32_t seed = 1; seed <= SPECTRUM_SEEDS; seed++) {
        WindField wind;
        start_held(&wind, seed, vec2_scale(heading, 10));
        step_for(&wind, 30, 1);
        for (int32_t i = 0; i < SPECTRUM_PIECES * SPECTRUM_SAMPLES; i++) {
            const int32_t sample = i % SPECTRUM_SAMPLES;
            wind_step(&wind, CENTRE_M, 0, SPECTRUM_DT_S);
            for (int32_t k = 0; k < PLACES * SPECTRUM_PROBES; k++) {
                int32_t place = k / SPECTRUM_PROBES, probe = k % SPECTRUM_PROBES;
                Vec2 v = wind_at_place(&wind, place, probe);
                Series *seen = &series[place][probe];
                seen->along[sample] = vec2_dot(v, heading) - 10;
                seen->across[sample] = v.y * heading.x - v.x * heading.y;
                if (sample == SPECTRUM_SAMPLES - 1) {
                    add_spectrum(&sum[place], seen);
                }
            }
        }
    }
}

TEST(spectrum_falls_like_real_wind_everywhere_in_a_cell) {
    const double friction_mps = 0.41 * 10 / log(10 / 0.03), u2 = friction_mps * friction_mps;
    Spectrum spectra[PLACES] = { 0 };
    measure_spectra(spectra);
    for (int32_t place = 0; place < PLACES; place++) {
        const Spectrum *s = &spectra[place];
        for (int32_t band = 0; band < SPECTRUM_BANDS; band++) {
            double n = 0.1 * pow(2, band + 0.5); /* n = f z / U, with z = U = 10 */
            CHECK_REL(s->across[band] / u2, 17 * n / pow(1 + 9.5 * n, 5.0 / 3), 0.3);
        }
        /* from the 0.14 Hz band to the 1.13 Hz band: S ~ f^slope, so f S ~ f^(slope + 1) */
        double slope = log(s->along[3] / s->along[0]) / log(8) - 1;
        printf("    place (%.2f, %.2f): slope along the wind %.2f (theory -1.67)\n",
               (double)PLACE[place].x, (double)PLACE[place].y, slope);
        CHECK_NEAR(slope, -5.0 / 3, 0.3);
    }
}

TEST(height_factor_is_the_log_law) {
    CHECK_NEAR(wind_height_factor(10, WIND_ROUGHNESS_SHORT_GRASS_M), 1.0, 1e-6);
    CHECK_NEAR(wind_height_factor(2, WIND_ROUGHNESS_SHORT_GRASS_M), 0.72295, 1e-4);
    CHECK_NEAR(wind_height_factor(0.5f, WIND_ROUGHNESS_SHORT_GRASS_M), 0.48431, 1e-4);
    CHECK_NEAR(wind_height_factor(2, WIND_ROUGHNESS_TALL_GRASS_M), 0.65051, 1e-4);
    CHECK_NEAR(wind_height_factor(WIND_ROUGHNESS_SHORT_GRASS_M, WIND_ROUGHNESS_SHORT_GRASS_M), 0.0,
               0.0);
    CHECK_NEAR(wind_height_factor(0, WIND_ROUGHNESS_SHORT_GRASS_M), 0.0, 0.0);
}

TEST(calm_is_calm) {
    WindField wind;
    start_held(&wind, SEED, ZERO);
    step_for(&wind, 10, SIM_DT_S);
    float strongest_mps = 0;
    for (int32_t i = 0; i < WIND_NODES * WIND_NODES; i++) {
        strongest_mps = fmaxf(strongest_mps, hypotf(wind.spline_u[i], wind.spline_v[i]));
    }
    CHECK(strongest_mps < 0.3f);
    CHECK_INT(wind.front_count, 0);
}

/* ---- gusts travel ---- */

TEST_F(Winds, gusts_drift_with_the_mean_wind_and_do_not_flicker_in_place) {
    const Vec2 mean_mps = { 6, -4.5f }; /* in 1 s: 4 nodes east, 3 south */
    WindField *before = &fixture->twin, *after = &fixture->wind;
    start_held(after, SEED, mean_mps);
    step_for(after, 20, 0.1f);
    *before = *after;
    step_for(after, 1, 0.1f);
    CHECK(pattern_correlation(before, after, 4, -3) > 0.9);
    CHECK(pattern_correlation(before, after, 0, 0) < 0.7);
}

/* ---- fronts: the twin is the same wind without them, so the difference is the fronts alone ----
 */

TEST_F(Winds, gust_front_crosses_at_1_2_times_the_mean_wind) {
    const float west_x_m = -8, east_x_m = 82;
    int32_t west_step = 0, east_step = 0, strongest_step = 0, last_step = 0;
    float strongest_mps = 0;
    start_held(&fixture->wind, SEED, (Vec2){ 10, 0 });
    for (int32_t step = 1; step <= 400; step++) {
        wind_step(&fixture->wind, CENTRE_M, 0, 0.05f);
        copy_without_fronts(fixture);
        float west_mps = front_push_at(fixture, west_x_m),
              east_mps = front_push_at(fixture, east_x_m);
        west_step = west_step == 0 && west_mps > 1 ? step : west_step;
        east_step = east_step == 0 && east_mps > 1 ? step : east_step;
        last_step = east_mps > 1 ? step : last_step;
        strongest_step = east_mps > strongest_mps ? step : strongest_step;
        strongest_mps = fmaxf(strongest_mps, east_mps);
    }
    REQUIRE(west_step > 0 && east_step > west_step);
    CHECK_NEAR((east_step - west_step) * 0.05, 90.0 / 12.0, 0.1);
    CHECK(strongest_mps > 2.9f && strongest_mps < 8.1f); /* 1.3 to 1.8 times the mean */
    /* it comes fast and leaves slowly */
    CHECK(2 * (strongest_step - east_step) < last_step - strongest_step);
}

TEST_F(Winds, front_is_born_outside_the_grid) {
    for (int32_t i = 0; i < 8; i++) {
        start_held(&fixture->wind, SEED, vec2_rot((Vec2){ 9, 0 }, 0.8f * (float)i));
        wind_step(&fixture->wind, CENTRE_M, 0, 1e-3f);
        CHECK_INT(fixture->wind.front_count, 1);
        copy_without_fronts(fixture);
        CHECK_NEAR(strongest_push(fixture), 0.0, 0.0);
    }
}

/* also that a front stays until its tail has left: a front that vanishes over the grid is a jump
 * of several m/s */
TEST_F(Winds, no_node_ever_jumps) {
    start_held(&fixture->wind, SEED, (Vec2){ 7, -7 });
    float largest_mps = 0;
    for (int32_t step = 0; step < 500; step++) { /* the first front comes, crosses and goes */
        fixture->twin = fixture->wind;
        wind_step(&fixture->wind, CENTRE_M, 0, 0.05f);
        largest_mps = fmaxf(largest_mps, strongest_push(fixture));
    }
    CHECK_INT(fixture->wind.front_count, 0);
    CHECK(largest_mps < 2.0f);
}

/* turned by 60 degrees, half of the wind still blows its way */
TEST_F(Winds, front_slows_and_fades_as_the_wind_turns_and_is_dropped_when_it_opposes) {
    WindField *wind = &fixture->wind;
    start_held(wind, SEED, (Vec2){ 10, 0 });
    step_for(wind, 9, 0.1f);
    REQUIRE(wind->front_count == 1);
    copy_without_fronts(fixture);
    float before_mps = strongest_push(fixture), before_x_m = wind->fronts[0].edge_m.x;
    wind_set_mean(wind, (Vec2){ 5, 8.660254f });
    wind_step(wind, CENTRE_M, 0, 0.1f);
    copy_without_fronts(fixture);
    CHECK_REL(strongest_push(fixture), 0.5 * (double)before_mps, 0.02);
    CHECK_NEAR(wind->fronts[0].edge_m.x - before_x_m, 1.2 * 5 * 0.1, 1e-3);
    wind_set_mean(wind, (Vec2){ -10, 1 });
    wind_step(wind, CENTRE_M, 0, 0.1f);
    CHECK_INT(wind->front_count, 0);
}

/* running at a front she meets more of them, running along fewer: (1.2 U + v) / 384 m a second */
TEST_F(Winds, fronts_met_go_with_the_way_against_them) {
    int32_t met[2] = { 0 };
    for (int32_t way = 0; way < 2; way++) {
        const float run_mps = way == 0 ? -4.8f : 4.8f;
        WindField *wind = &fixture->wind;
        start_held(wind, SEED, (Vec2){ 8, 0 });
        for (int32_t i = 1; i <= 400; i++) {
            uint32_t rng_state = wind->rng.state;
            wind_step(wind, (Vec2){ CENTRE_M.x + run_mps * (float)i, CENTRE_M.y }, 0, 1);
            met[way] += wind->rng.state != rng_state; /* only a new front draws numbers */
        }
    }
    CHECK_NEAR(met[0], 400 * (9.6 + 4.8) / 384, 3);
    CHECK_NEAR(met[1], 400 * (9.6 - 4.8) / 384, 3);
}

TEST_F(Winds, running_to_and_fro_lays_no_fronts_close_together) {
    WindField *wind = &fixture->wind;
    float x_m = CENTRE_M.x, last_front_x_m = 1e6f, closest_m = 1e9f;
    int32_t born = 0;
    start_held(wind, SEED, (Vec2){ 2, 0 });
    for (int32_t i = 0; i < 1200; i++) { /* 20 min; 20 s each way at a sprint */
        uint32_t rng_state = wind->rng.state;
        x_m += i / 20 % 2 == 0 ? -6.5f : 6.5f;
        wind_step(wind, (Vec2){ x_m, CENTRE_M.y }, 0, 1);
        last_front_x_m += 1.2f * 2; /* it goes on, also where the field forgot it */
        if (wind->rng.state != rng_state) {
            float front_x_m = wind->fronts[wind->front_count - 1].edge_m.x;
            closest_m = fminf(closest_m, last_front_x_m - front_x_m);
            last_front_x_m = front_x_m;
            born++;
        }
    }
    CHECK(born > 4);
    CHECK(closest_m > 182); /* 192, less what the two move in the step that brings a front */
}

TEST_F(Winds, more_fronts_than_there_is_room_for_are_left_out) {
    WindField *wind = &fixture->wind;
    start_held(wind, SEED, (Vec2){ 8, 0 });
    for (int32_t i = 0; i < 2 * WIND_FRONTS_MAX; i++) {
        wind->next_front_in_m = 0;
        wind_step(wind, CENTRE_M, 0, 0.1f);
    }
    CHECK_INT(wind->front_count, WIND_FRONTS_MAX);
}

/* 1.3 to 1.8 with the square of a uniform draw: a mean of 1.3 + 0.5 / 3 */
TEST_F(Winds, strong_fronts_are_rarer_than_weak_ones) {
    WindField *wind = &fixture->wind;
    Moments speed_up = { 0 };
    start_held(wind, SEED, (Vec2){ 8, 0 });
    for (int32_t i = 0; i < 300; i++) {
        wind->next_front_in_m = 0;
        wind->front_count = 0;
        wind_step(wind, CENTRE_M, 0, 0.01f);
        moments_add(&speed_up, wind->fronts[0].speed_up);
    }
    CHECK_NEAR(moments_mean(&speed_up), 0.3 + 0.5 / 3, 0.02);
    CHECK(speed_up.min > 0.299 && speed_up.max < 0.801);
}

/* The fronts add 0.467 x 1/2 x 40 m / 384 m of the mean, so between them it blows that much less
 * and the time mean stays what was asked for. */
TEST_F(Winds, wind_between_fronts_makes_room_for_them) {
    WindField *wind = &fixture->wind;
    start_held(wind, SEED, (Vec2){ 10, 0 });
    memset(wind->gusts.along, 0, sizeof wind->gusts.along);
    memset(wind->gusts.across, 0, sizeof wind->gusts.across);
    wind_step(wind, CENTRE_M, 0, 0);
    CHECK_INT(wind->front_count, 0);
    CHECK_NEAR(wind_at_ref(wind, CENTRE_M.x, CENTRE_M.y).x, 10 - 0.24306, 1e-4);
}

TEST(fronts_come_every_20_to_60_seconds_at_8_mps) {
    WindField wind;
    start_held(&wind, SEED, (Vec2){ 0, 8 });
    float last_s = 0, shortest_s = 1e9f, longest_s = 0;
    uint32_t rng_state = wind.rng.state;
    for (float t = 1; t < 600; t++) {
        wind_step(&wind, CENTRE_M, 0, 1);
        if (wind.rng.state != rng_state) { /* only a new front draws random numbers */
            shortest_s = last_s > 0 ? fminf(shortest_s, t - last_s) : shortest_s;
            longest_s = last_s > 0 ? fmaxf(longest_s, t - last_s) : longest_s;
            last_s = t;
            rng_state = wind.rng.state;
        }
    }
    CHECK(shortest_s >= 19 && shortest_s < 30);
    CHECK(longest_s <= 61 && longest_s > 45);
}

/* ---- one answer, however it is asked ---- */

TEST_F(Winds, row_gives_what_the_points_give) {
    enum { COUNT = 1003 }; /* no multiple of a block */
    const WindField *wind = &fixture->wind;
    const float spacing_m[] = { 0.25f, 0.11f, 3.7f };
    const float beyond = 12345.0f;
    for (int32_t s = 0; s < 3; s++) {
        float u[COUNT + 1], v[COUNT + 1];
        u[COUNT] = v[COUNT] = beyond;
        WindRow row = { CENTRE_M.x - 70, 80.3f, spacing_m[s], COUNT, 0.5f }; /* from off the grid */
        wind_row(wind, row, u, v);
        float worst = 0;
        for (int32_t i = 0; i < COUNT; i++) {
            Vec2 point = wind_at_ref(wind, row.x0_m + (float)i * row.dx_m, row.y_m);
            worst = fmaxf(worst, fabsf(u[i] - 0.5f * point.x));
            worst = fmaxf(worst, fabsf(v[i] - 0.5f * point.y));
        }
        CHECK_NEAR(worst, 0.0, 1e-4);
        CHECK(u[COUNT] == beyond && v[COUNT] == beyond);
    }
}

/* a B-spline gives a straight line back as it is, wherever it is read */
TEST_F(Winds, wind_that_rises_evenly_is_read_as_it_is) {
    WindField *wind = &fixture->wind;
    for (int32_t i = 0; i < WIND_NODES * WIND_NODES; i++) {
        float x_m = (float)(wind->first_ix + i % WIND_NODES) * WIND_CELL_M;
        float y_m = (float)(wind->first_iy + i / WIND_NODES) * WIND_CELL_M;
        wind->spline_u[i] = 0.1f * x_m - 0.02f * y_m;
        wind->spline_v[i] = 0.03f * x_m + 0.2f * y_m;
    }
    for (int32_t i = 0; i < 50; i++) {
        float x_m = 10.3f + 1.07f * (float)i, y_m = 130.1f - 1.31f * (float)i;
        Vec2 v = wind_at_ref(wind, x_m, y_m);
        CHECK_NEAR(v.x, 0.1f * x_m - 0.02f * y_m, 1e-4);
        CHECK_NEAR(v.y, 0.03f * x_m + 0.2f * y_m, 1e-4);
    }
}

TEST_F(Winds, wind_at_a_place_does_not_depend_on_where_the_hero_is) {
    wind_step(&fixture->wind, CENTRE_M, 0, SIM_DT_S);
    fixture->twin = fixture->wind;
    wind_step(&fixture->wind, CENTRE_M, 0, 0);
    wind_step(&fixture->twin, (Vec2){ CENTRE_M.x + 31, CENTRE_M.y - 23 }, 0, 0);
    Vec2 here = wind_at_ref(&fixture->wind, 50.3f, 81.7f);
    Vec2 same = wind_at_ref(&fixture->twin, 50.3f, 81.7f);
    CHECK_NEAR(same.x, here.x, 1e-4);
    CHECK_NEAR(same.y, here.y, 1e-4);
}

/* the scrolled pattern against one filled from nothing after a jump of a kilometre */
TEST_F(Winds, pattern_scrolled_in_any_direction_has_the_same_bits_as_a_fresh_one) {
    WindField *walked = &fixture->wind, *jumped = &fixture->twin;
    const Vec2 legs_m[] = { { 2.7f, 0 }, { 0, 3.1f }, { -7, -5 }, { 1.9f, -2.3f }, { -4, 6 } };
    Vec2 at = CENTRE_M;
    for (int32_t i = 0; i < 40; i++) {
        at = vec2_add(at, legs_m[i % 5]);
        wind_step(walked, at, 0, 0);
    }
    wind_step(jumped, (Vec2){ 1000, 1000 }, 0, 0);
    wind_step(jumped, at, 0, 0);
    CHECK(!memcmp(walked->gusts.along, jumped->gusts.along, sizeof walked->gusts.along));
    CHECK(!memcmp(walked->gusts.across, jumped->gusts.across, sizeof walked->gusts.across));
}

/* ---- the slow changes ---- */

TEST(weather_wanders_through_all_directions_with_calms_and_gales) {
    Moments speed = { 0 };
    int32_t quadrant[4] = { 0 };
    for (int32_t i = 0; i < 60; i++) { /* a year, every 146 hours */
        WindField wind;
        wind_init(&wind, SEED, CENTRE_M, i * 146 / 24.0);
        moments_add(&speed, vec2_len(wind.mean_mps));
        quadrant[(wind.mean_mps.x > 0) + 2 * (wind.mean_mps.y > 0)]++;
    }
    CHECK_NEAR(moments_mean(&speed), 5.0, 1.0);
    CHECK(speed.min < 1.5 && speed.max > 9 && speed.max < 20);
    for (int32_t i = 0; i < 4; i++) {
        CHECK(quadrant[i] > 5);
    }
}

TEST(mean_wind_follows_the_calendar_without_a_jump) {
    WindField wind;
    wind_init(&wind, SEED, CENTRE_M, 10);
    Vec2 start = wind.mean_mps;
    float largest_step_mps = 0;
    for (int32_t i = 0; i < 240; i++) { /* two minutes, in which the calendar leaps */
        Vec2 last = wind.mean_mps;
        wind_step(&wind, CENTRE_M, i < 2 ? 10 : 10.5, 0.5f);
        largest_step_mps = fmaxf(largest_step_mps, vec2_len(vec2_sub(wind.mean_mps, last)));
    }
    WindField later;
    wind_init(&later, SEED, CENTRE_M, 10.5);
    CHECK(vec2_len(vec2_sub(later.mean_mps, start)) > 1);
    CHECK_NEAR(vec2_len(vec2_sub(wind.mean_mps, later.mean_mps)), 0.0, 0.1);
    CHECK(largest_step_mps < 0.5f); /* 1 m/s per second */
}

TEST(held_mean_stays_until_it_is_let_go) {
    WindField wind;
    wind_init(&wind, SEED, CENTRE_M, 3);
    wind_set_mean(&wind, (Vec2){ 5, -2 });
    step_for(&wind, 5, 0.1f);
    CHECK_NEAR(wind.mean_mps.x, 5.0, 0.0);
    CHECK_NEAR(wind.mean_mps.y, -2.0, 0.0);
    wind_follow_weather(&wind);
    step_for(&wind, 5, 0.1f);
    CHECK(fabsf(wind.mean_mps.x - 5) > 0.1f);
}

/* ---- determinism ---- */

TEST(ten_seconds_of_wind_are_the_golden_ones) {
    WindField wind;
    wind_init(&wind, SEED, CENTRE_M, 171.25);
    for (int32_t i = 0; i < 10 * SIM_HZ; i++) {
        Vec2 centre_m = { CENTRE_M.x + 0.1f * (float)i, CENTRE_M.y - 0.03f * (float)i };
        wind_step(&wind, centre_m, 171.25 + i / 86400.0, SIM_DT_S);
    }
    CHECK_GOLDEN("state", wind_hash(&wind));
    CHECK_GOLDEN("field", field_hash(&wind));
}

TEST_F(Winds, hash_sees_a_change_in_every_part_of_the_state) {
    WindField *wind = &fixture->wind;
    step_for(wind, 1, SIM_DT_S);
    REQUIRE(wind->front_count > 0);
    uint32_t hash = wind_hash(wind);
    wind->seed++;
    CHECK(hash_moved(wind, &hash));
    wind->rng.state++;
    CHECK(hash_moved(wind, &hash));
    wind->mean_mps.y += 1;
    CHECK(hash_moved(wind, &hash));
    wind->mean_is_held = !wind->mean_is_held;
    CHECK(hash_moved(wind, &hash));
    wind->drift_x_m += 1;
    CHECK(hash_moved(wind, &hash));
    wind->drift_y_m += 1;
    CHECK(hash_moved(wind, &hash));
    wind->centre_m.x += 1;
    CHECK(hash_moved(wind, &hash));
    wind->next_front_in_m += 1;
    CHECK(hash_moved(wind, &hash));
    wind->fronts[0].speed_up += 0.1f;
    CHECK(hash_moved(wind, &hash));
    wind->front_count = 0;
    CHECK(hash_moved(wind, &hash));
}

static bool winds_setup(Winds *fixture) {
    start_held(&fixture->wind, SEED, (Vec2){ 7, 3 });
    start_held(&fixture->twin, SEED, (Vec2){ 7, 3 });
    return true;
}

static void winds_teardown(Winds *fixture) {
    (void)fixture;
}

static void start_held(WindField *wind, uint32_t seed, Vec2 mean_mps) {
    wind_init(wind, seed, CENTRE_M, 0);
    wind_set_mean(wind, mean_mps);
    wind_step(wind, CENTRE_M, 0, 0);
}

static void step_for(WindField *wind, float seconds, float dt_s) {
    int32_t steps = (int32_t)lroundf(seconds / dt_s);
    for (int32_t i = 0; i < steps; i++) {
        wind_step(wind, CENTRE_M, 0, dt_s);
    }
}

/* nine points 38 m apart, turned to along and across the mean */
static void add_probes(const WindField *wind, Gusts *gusts) {
    Vec2 heading = vec2_norm(wind->mean_mps);
    for (int32_t i = 0; i < 9; i++) {
        float x_m = CENTRE_M.x + 38.3f * (float)(i % 3 - 1),
              y_m = CENTRE_M.y + 38.3f * (float)(i / 3 - 1);
        Vec2 v = wind_at_ref(wind, x_m, y_m);
        float along_mps = vec2_dot(v, heading), across_mps = v.y * heading.x - v.x * heading.y;
        moments_add(&gusts->along, along_mps);
        moments_add(&gusts->across, across_mps);
        correlation_add(&gusts->both, along_mps, across_mps);
    }
}

/* of `after` with `before` moved by (cols, rows), both components, where the two overlap */
static double pattern_correlation(const WindField *before, const WindField *after, int32_t cols,
                                  int32_t rows) {
    Correlation u = { 0 }, v = { 0 };
    for (int32_t row = 8; row < WIND_NODES - 8; row++) {
        for (int32_t col = 8; col < WIND_NODES - 8; col++) {
            int32_t now = col + row * WIND_NODES, then = now - cols - rows * WIND_NODES;
            correlation_add(&u, before->spline_u[then], after->spline_u[now]);
            correlation_add(&v, before->spline_v[then], after->spline_v[now]);
        }
    }
    return fmin(correlation_r(&u), correlation_r(&v));
}

static float front_push_at(const Winds *winds, float x_m) {
    return wind_at_ref(&winds->wind, x_m, 90).x - wind_at_ref(&winds->twin, x_m, 90).x;
}

/* into the twin */
static void copy_without_fronts(Winds *winds) {
    winds->twin = winds->wind;
    winds->twin.front_count = 0;
    winds->twin.next_front_in_m = 1e6f;
    wind_step(&winds->twin, CENTRE_M, 0, 0);
}

/* the largest difference between the two winds at any node */
static float strongest_push(const Winds *winds) {
    const WindField *a = &winds->wind, *b = &winds->twin;
    float largest_mps = 0;
    for (int32_t i = 0; i < WIND_NODES * WIND_NODES; i++) {
        float u = a->spline_u[i] - b->spline_u[i], v = a->spline_v[i] - b->spline_v[i];
        largest_mps = fmaxf(largest_mps, hypotf(u, v));
    }
    return largest_mps;
}

static uint32_t field_hash(const WindField *wind) {
    uint32_t hash = fnv1a_bytes(FNV1A_OFFSET_BASIS, wind->spline_u, sizeof wind->spline_u);
    return fnv1a_bytes(hash, wind->spline_v, sizeof wind->spline_v);
}

static bool hash_moved(const WindField *wind, uint32_t *last_hash) {
    uint32_t hash = wind_hash(wind);
    bool moved = hash != *last_hash;
    *last_hash = hash;
    return moved;
}
