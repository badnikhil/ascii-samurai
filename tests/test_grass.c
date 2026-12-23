#include "check.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "grass.h"
#include "grass_blade.h"

#define WORLD_POSTS 96
#define SEED 21
#define FULL_LENGTH_CM 50
#define FREQUENCY_HZ (0.8 / 0.5) /* GRASS_SWAY_MPS over the length */
#define PI 3.14159265358979
#define DAMPED (0.95393920141695) /* sqrt(1 - 0.3^2): a damped swing is this much slower */

/* a few awake tiles, so that a thousand steps are quick, and ground enough for a meadow's pattern;
 * neither starts at the world's corner */
static const GroundRect LAWN = { 128, 96, 192, 144 };
static const GroundRect MEADOW = { 32, 16, 288, 304 };
static const GrassShoots UNCUT = { .full_length_m = 0.5f, .length_m = 0.5f, .max_lag_s = 0.1f };
static const Vec2 FOCUS = { 40.0f, 30.0f }; /* active rect x 8..72 m, y 8..56 m */
static const GroundCell PROBE = { 163, 121 };
static const GroundCell FIRST_AWAKE = { 32, 121 }; /* on the west edge of the active rect */
static const GroundCell SLEEPER = { 200, 280 };    /* 50 m, 70 m: outside the active rect */

typedef struct {
    Terrain terrain;
    SimClock clock;
    GroundGrid grid;
    Grass grass;
} Lawn;

typedef Lawn Meadow;

static bool lawn_setup(Lawn *fixture);
static bool meadow_setup(Meadow *fixture);
static void lawn_teardown(Lawn *fixture);
static bool start_sown(Lawn *lawn, GroundRect extent);
static void plant_evenly(Grass *grass, uint8_t length_cm, uint8_t max_length_cm);
static void step(Lawn *lawn, Vec2 focus, int32_t steps);
static float lean_x(const Lawn *lawn);
static int32_t steps_to_upright(Lawn *lawn);
static double energy(const Lawn *lawn);
static int32_t cells_with(const Lawn *lawn, const uint8_t *field, uint8_t from, uint8_t to);

FIXTURE(Lawn, lawn_setup, lawn_teardown)
FIXTURE(Meadow, meadow_setup, lawn_teardown)

/* the sway */

TEST_F(Lawn, plucked_tuft_crosses_upright_every_half_period) {
    grass_pluck(&fixture->grass, (Vec2){ 0.5f, 0 });
    const double half_period_steps = 60.0 / (2 * FREQUENCY_HZ * DAMPED);
    steps_to_upright(fixture);
    for (int32_t swing = 0; swing < 3; swing++) {
        CHECK_NEAR(steps_to_upright(fixture), half_period_steps, 1);
    }
}

TEST_F(Lawn, plucked_tuft_swings_37_percent_past_upright_and_then_14_back) {
    grass_pluck(&fixture->grass, (Vec2){ 0.5f, 0 });
    float lowest = 0, highest_after = 0;
    for (int32_t i = 0; i < 60; i++) {
        step(fixture, FOCUS, 1);
        lowest = fminf(lowest, lean_x(fixture));
        if (lowest < 0 && lean_x(fixture) > 0) {
            highest_after = fmaxf(highest_after, lean_x(fixture));
        }
    }
    CHECK_NEAR(lowest / -0.5f, exp(-PI * 0.3 / DAMPED), 0.03);
    CHECK_NEAR(highest_after / 0.5f, exp(-2 * PI * 0.3 / DAMPED), 0.02);
}

/* 4.6 time constants, where the envelope is at 1 % */
TEST_F(Lawn, plucked_tuft_is_within_1_percent_after_4_6_time_constants) {
    grass_pluck(&fixture->grass, (Vec2){ 0.5f, 0 });
    step(fixture, FOCUS, (int32_t)ceil(60 * 4.6 / (0.3 * 2 * PI * FREQUENCY_HZ)));
    CHECK_NEAR(lean_x(fixture), 0, 0.005 / DAMPED);
}

TEST_F(Lawn, tuft_plucked_in_mid_swing_starts_from_rest) {
    grass_pluck(&fixture->grass, (Vec2){ 0.5f, 0.5f });
    step(fixture, FOCUS, 5);
    grass_pluck(&fixture->grass, (Vec2){ 0.5f, 0.5f });
    const GrassSway sway = grass_sway_at(&fixture->grass, PROBE);
    CHECK_NEAR(sway.rate_rad_s.x, 0, 0);
    CHECK_NEAR(sway.rate_rad_s.y, 0, 0);
}

TEST_F(Lawn, energy_never_grows_without_a_push) {
    grass_pluck(&fixture->grass, (Vec2){ 0.9f, -0.4f });
    double before = energy(fixture);
    for (int32_t i = 0; i < 200; i++) {
        step(fixture, FOCUS, 1);
        CHECK(energy(fixture) <= before);
        before = energy(fixture);
    }
}

/* the stiffest tuft there is: a step is 0.63 of its radian */
TEST_F(Lawn, stubble_at_6_hz_comes_to_rest_too) {
    plant_evenly(&fixture->grass, 3, FULL_LENGTH_CM);
    grass_pluck(&fixture->grass, (Vec2){ 1.2f, 0.7f });
    step(fixture, FOCUS, 60);
    CHECK_NEAR(lean_x(fixture), 0, 0);
}

TEST_F(Lawn, tuft_at_rest_stays_exactly_where_it_is) {
    grass_pluck(&fixture->grass, (Vec2){ 0.5f, 0.3f });
    step(fixture, FOCUS, 600);
    const uint32_t at_rest = grass_hash(&fixture->grass);
    CHECK_NEAR(lean_x(fixture), 0, 0);
    step(fixture, FOCUS, 1000);
    CHECK(grass_hash(&fixture->grass) == at_rest);
}

TEST_F(Lawn, tuft_settles_exactly_at_its_target) {
    grass_set_target(&fixture->grass, (Vec2){ 0.4f, -0.7f });
    step(fixture, FOCUS, 600);
    const GrassSway sway = grass_sway_at(&fixture->grass, PROBE);
    CHECK_NEAR(sway.lean_rad.x, 0.4f, 0);
    CHECK_NEAR(sway.lean_rad.y, -0.7f, 0);
    CHECK_NEAR(vec2_len(sway.rate_rad_s), 0, 0);
}

TEST_F(Lawn, no_tuft_bends_below_the_ground) {
    grass_pluck(&fixture->grass, (Vec2){ -1.0f, -1.0f });
    grass_set_target(&fixture->grass, (Vec2){ 1.0f, 1.0f });
    float furthest = 0;
    int32_t stops = 0;
    for (int32_t i = 0; i < 40; i++) {
        step(fixture, FOCUS, 1);
        stops += vec2_len(grass_sway_at(&fixture->grass, PROBE).rate_rad_s) == 0;
        furthest = fmaxf(furthest, vec2_len(grass_sway_at(&fixture->grass, PROBE).lean_rad));
    }
    CHECK(stops > 0);        /* the ground takes its speed */
    CHECK(furthest > 1.42f); /* it does get there: undisturbed it would overshoot to 2.5 */
    CHECK(furthest <= GRASS_MAX_LEAN_RAD);
}

/* 0.8 m/s over the length; cut to half its length a shoot is four times as fast */
TEST(frequency_goes_with_the_length_and_with_the_square_of_a_cut) {
    CHECK_REL(grass_frequency_rad_s(0.5f, 0.5f), 2 * PI * 1.6, 1e-4);
    CHECK_REL(grass_frequency_rad_s(0.8f, 0.8f), 2 * PI * 1.0, 1e-4);
    CHECK_REL(grass_frequency_rad_s(0.4f, 0.8f), 2 * PI * 4.0, 1e-4);
}

TEST(frequency_stays_inside_what_a_step_can_follow) {
    CHECK_REL(grass_frequency_rad_s(0.02f, 0.9f), 2 * PI * 6.0, 1e-6);
    CHECK_REL(grass_frequency_rad_s(0, 0.9f), 2 * PI * 6.0, 1e-6);
    CHECK_REL(grass_frequency_rad_s(0, 0), 2 * PI * 0.3, 1e-6); /* bare */
}

/* the active rect */

TEST_F(Lawn, sway_stays_with_its_tuft_when_the_active_rect_moves) {
    Lawn still = { 0 };
    REQUIRE(lawn_setup(&still));
    Lawn *const lawns[] = { fixture, &still };
    for (int32_t i = 0; i < 2; i++) {
        Grass *grass = &lawns[i]->grass;
        const int32_t probe = grass_sway_index(grass, PROBE);
        grass->lean_x[probe] = 0.5f;
        grass->target_x[probe] = 0.1f;
        grass->target_y[probe] = 0.3f;
    }
    step(&still, FOCUS, 3);
    step(fixture, (Vec2){ FOCUS.x + 8, FOCUS.y - 4 }, 1);
    step(fixture, (Vec2){ FOCUS.x - 4, FOCUS.y + 8 }, 1);
    step(fixture, FOCUS, 1);
    const GrassSway moved = grass_sway_at(&fixture->grass, PROBE);
    const GrassSway stayed = grass_sway_at(&still.grass, PROBE);
    CHECK_NEAR(moved.lean_rad.x, stayed.lean_rad.x, 0);
    CHECK_NEAR(moved.lean_rad.y, stayed.lean_rad.y, 0);
    CHECK_NEAR(moved.rate_rad_s.x, stayed.rate_rad_s.x, 0);
    CHECK_NEAR(moved.rate_rad_s.y, stayed.rate_rad_s.y, 0);
    CHECK(stayed.lean_rad.y > 0);
    const GroundCell neighbour = { PROBE.ix + 1, PROBE.iy };
    CHECK_NEAR(grass_sway_at(&fixture->grass, neighbour).lean_rad.x, 0, 0);
    lawn_teardown(&still);
}

TEST_F(Lawn, tuft_that_fell_asleep_leaning_wakes_at_rest) {
    grass_pluck(&fixture->grass, (Vec2){ 0.5f, 0.5f });
    step(fixture, (Vec2){ 1000.0f, 30.0f }, 1);
    CHECK_NEAR(lean_x(fixture), 0, 0);
    step(fixture, FOCUS, 1);
    CHECK_NEAR(lean_x(fixture), 0, 0);
}

TEST_F(Meadow, sleeping_grass_stands_still) {
    grass_pluck(&fixture->grass, (Vec2){ 0.5f, 0.5f });
    CHECK_NEAR(grass_sway_at(&fixture->grass, SLEEPER).lean_rad.x, 0, 0);
    const GrassSway edge = grass_sway_at(&fixture->grass, FIRST_AWAKE);
    const GrassSway beyond =
        grass_sway_at(&fixture->grass, (GroundCell){ FIRST_AWAKE.ix - 1, FIRST_AWAKE.iy });
    CHECK_NEAR(edge.lean_rad.x, 0.5f, 0);
    CHECK_NEAR(beyond.lean_rad.x, 0, 0);
}

/* the meadow */

TEST_F(Meadow, sown_meadow_has_tall_and_short_grass_and_bare_patches) {
    const int32_t cells = fixture->grid.cols * fixture->grid.rows;
    const Grass *grass = &fixture->grass;
    const int32_t bare = cells_with(fixture, grass->cover, 0, 0);
    CHECK(bare > cells / 20 && bare < cells / 2);
    CHECK(cells_with(fixture, grass->length_cm, 5, 20) > cells / 10);
    CHECK(cells_with(fixture, grass->length_cm, 40, 65) > cells / 10);
    CHECK(cells_with(fixture, grass->length_cm, 66, 90) > cells / 10);
    CHECK_INT(cells_with(fixture, grass->length_cm, 0, 0), bare);
    CHECK_INT(cells_with(fixture, grass->length_cm, 21, 39), 0);
    CHECK_INT(cells_with(fixture, grass->length_cm, 91, 255), 0);
}

/* clumps: a tuft is much more like its neighbour than like one 10 m off */
TEST_F(Meadow, neighbouring_tufts_are_alike) {
    double near_sum = 0, far_sum = 0;
    for (int32_t row = 0; row < fixture->grid.rows; row++) {
        const uint8_t *cover = fixture->grass.cover + row * fixture->grid.cols;
        for (int32_t col = 0; col + 40 < fixture->grid.cols; col++) {
            near_sum += abs(cover[col] - cover[col + 1]);
            far_sum += abs(cover[col] - cover[col + 40]);
        }
    }
    CHECK(near_sum < 0.4 * far_sum);
}

TEST_F(Meadow, nothing_grows_under_the_sea_or_on_a_rock_face) {
    Terrain *t = &fixture->terrain;
    for (int32_t i = 0; i < t->posts_x * t->posts_y; i++) {
        const int32_t x = i % t->posts_x, y = i / t->posts_x;
        t->height[i] = x < 40 ? -0.5f : (float)y * 3; /* the west is flooded, the rest a wall */
    }
    grass_sow(&fixture->grass, t);
    CHECK_INT(cells_with(fixture, fixture->grass.cover, 1, 255), 0);
    for (int32_t i = 0; i < t->posts_x * t->posts_y; i++) {
        t->height[i] = (float)(i / t->posts_x) * 0.9f; /* 42 degrees */
    }
    grass_sow(&fixture->grass, t);
    CHECK(cells_with(fixture, fixture->grass.cover, 1, 255) > 1000);
}

TEST_F(Meadow, sown_meadow_after_a_pluck_is_the_recorded_one) {
    grass_pluck(&fixture->grass, (Vec2){ 0.5f, 0.2f });
    step(fixture, FOCUS, 20);
    CHECK_GOLDEN("meadow_plucked_20_steps", grass_hash(&fixture->grass));
}

TEST_F(Meadow, seed_decides_the_meadow) {
    const uint32_t first = fixture->grass.sown_hash;
    grass_sow(&fixture->grass, &fixture->terrain);
    CHECK(fixture->grass.sown_hash == first);
    Meadow other = { 0 };
    REQUIRE(meadow_setup(&other));
    other.grass.seed++;
    grass_sow(&other.grass, &other.terrain);
    int32_t changed = 0;
    const int32_t cells = fixture->grid.cols * fixture->grid.rows;
    for (int32_t i = 0; i < cells; i++) {
        changed += other.grass.length_cm[i] != fixture->grass.length_cm[i];
    }
    CHECK(changed > cells / 2);
    lawn_teardown(&other);
}

/* the hash */

TEST_F(Lawn, hash_sees_every_field) {
    Grass *grass = &fixture->grass;
    const int32_t stored = ground_index(&fixture->grid, PROBE.ix, PROBE.iy);
    const int32_t awake = grass_sway_index(grass, PROBE);
    uint8_t *bytes[] = { grass->species, grass->cover, grass->length_cm, grass->max_length_cm };
    float *floats[] = { grass->lean_x, grass->lean_y,   grass->rate_x,
                        grass->rate_y, grass->target_x, grass->target_y };
    uint32_t before = grass_hash(grass);
    for (int32_t i = 0; i < 4; i++) {
        bytes[i][stored]++;
        CHECK(grass_hash(grass) != before);
        before = grass_hash(grass);
    }
    for (int32_t i = 0; i < 6; i++) {
        floats[i][awake] += 0.25f;
        CHECK(grass_hash(grass) != before);
        before = grass_hash(grass);
    }
    grass->sway_rect.ix0++;
    CHECK(grass_hash(grass) != before);
}

/* the rest of the island, where nothing is awake */
TEST_F(Meadow, hash_sees_what_was_sown_outside_the_active_rect) {
    const uint32_t before = grass_hash(&fixture->grass);
    const Vec2 at = ground_cell_centre(SLEEPER);
    terrain_add_hill(&fixture->terrain, at, -5.0f, 2.0f); /* a pond there */
    grass_sow(&fixture->grass, &fixture->terrain);
    CHECK(grass_hash(&fixture->grass) != before);
}

/* single blades */

TEST(blade_is_the_same_whenever_it_is_asked_for_and_no_two_are_alike) {
    const GrassBlade a = grass_blade(SEED, PROBE, 0, UNCUT),
                     again = grass_blade(SEED, PROBE, 0, UNCUT);
    const GrassBlade next = grass_blade(SEED, PROBE, 1, UNCUT);
    CHECK_NEAR(a.foot_m.x, again.foot_m.x, 0);
    CHECK_NEAR(a.tone, again.tone, 0);
    CHECK(a.foot_m.x != next.foot_m.x);
    CHECK(a.length_m != next.length_m);
    CHECK(a.rest_lean_rad.x != next.rest_lean_rad.x);
}

TEST(blades_stand_in_their_cell_and_fill_the_range_of_every_property) {
    float least[6] = { 9, 9, 9, 9, 9, 9 }, most[6] = { -9, -9, -9, -9, -9, -9 };
    for (int32_t ix = -100; ix < 100; ix++) {
        for (int32_t nth = 0; nth < GRASS_CELL_BLADES; nth++) {
            const GroundCell cell = { ix, 3 - ix };
            const GrassBlade b = grass_blade(SEED, cell, nth, UNCUT);
            const float seen[6] = { b.foot_m.x * 4 - (float)cell.ix,
                                    b.foot_m.y * 4 - (float)cell.iy,
                                    b.length_m,
                                    b.width,
                                    b.tone,
                                    b.lag_s };
            for (int32_t i = 0; i < 6; i++) {
                least[i] = fminf(least[i], seen[i]);
                most[i] = fmaxf(most[i], seen[i]);
            }
        }
    }
    const float from[6] = { 0, 0, 0.30f, 0, 0, 0 }, to[6] = { 1, 1, 0.50f, 1, 1, 0.1f };
    for (int32_t i = 0; i < 6; i++) {
        const float slack = (to[i] - from[i]) * 0.02f;
        CHECK_NEAR(least[i], from[i] + slack / 2, slack);
        CHECK_NEAR(most[i], to[i] - slack / 2, slack);
    }
}

TEST(cut_takes_the_tops_and_leaves_the_shorter_blades) {
    const GrassShoots cut = { .full_length_m = 0.5f, .length_m = 0.35f };
    int32_t cut_blades = 0;
    for (int32_t ix = 0; ix < 200; ix++) {
        const GroundCell cell = { ix, 0 };
        const float before_m = grass_blade(SEED, cell, 0, UNCUT).length_m;
        const float after_m = grass_blade(SEED, cell, 0, cut).length_m;
        CHECK_NEAR(after_m, fminf(before_m, 0.35f), 0);
        cut_blades += before_m > 0.35f;
    }
    CHECK_NEAR(cut_blades, 150, 25); /* lengths are even from 0.3 to 0.5 m: three quarters */
}

/* after a pluck of 30 degrees; a blade droops by up to 0.36 rad of its own each way, taken off here
 */
TEST_F(Lawn, no_blade_swings_much_further_than_its_tuft) {
    static const uint8_t LENGTHS_CM[] = { 5, 10, 20, 40, 90 };
    for (size_t i = 0; i < sizeof LENGTHS_CM; i++) {
        plant_evenly(&fixture->grass, LENGTHS_CM[i], LENGTHS_CM[i]);
        grass_pluck(&fixture->grass, (Vec2){ 0.5236f, 0 });
        const float length_m = (float)LENGTHS_CM[i] / 100;
        GrassBlade latest = { .length_m = 1 };
        latest.lag_s = grass_shoots(length_m, length_m).max_lag_s;
        CHECK(latest.lag_s > 0.01f);
        float furthest = 0;
        for (int32_t k = 0; k < 60; k++) {
            step(fixture, FOCUS, 1);
            const GrassTip tip = grass_blade_tip(&latest, grass_sway_at(&fixture->grass, PROBE), 0);
            furthest = fmaxf(furthest, fabsf(tip.east));
        }
        CHECK(furthest < sinf(0.5236f * 1.15f));
    }
}

TEST(tip_of_a_leaning_blade_is_its_length_away_in_the_direction_of_the_lean) {
    const GrassBlade blade = { .length_m = 0.8f };
    for (float rad = 0; rad <= GRASS_MAX_LEAN_RAD; rad += 0.05f) {
        const GrassSway sway = { { 0.6f * rad, -0.8f * rad }, { 0, 0 } };
        const GrassTip tip = grass_blade_tip(&blade, sway, 0);
        CHECK_NEAR(tip.east, 0.8 * 0.6 * sin((double)rad), 1e-4);
        CHECK_NEAR(tip.north, 0.8 * -0.8 * sin((double)rad), 1e-4);
        CHECK_NEAR(tip.up, 0.8 * cos((double)rad), 1e-4);
    }
}

TEST(tip_never_goes_below_the_ground) {
    const GrassBlade blade = { .length_m = 0.8f, .rest_lean_rad = { 0.4f, 0 } };
    const GrassTip tip = grass_blade_tip(&blade, (GrassSway){ { 1.4f, 0 }, { 0, 0 } }, 0);
    CHECK(tip.up > 0);
    CHECK(tip.east > 0.7f);
}

/* half a step back from a state is half way to the state before it; a blade with a lag is later */
TEST_F(Lawn, tip_between_two_steps_lies_between_them) {
    const GrassBlade prompt = { .length_m = 0.5f }, late = { .length_m = 0.5f, .lag_s = 0.05f };
    grass_pluck(&fixture->grass, (Vec2){ 0.5f, 0 });
    step(fixture, FOCUS, 5);
    const float before = lean_x(fixture);
    step(fixture, FOCUS, 1);
    const GrassSway now = grass_sway_at(&fixture->grass, PROBE);
    const GrassTip half_way = grass_blade_tip(&prompt, now, SIM_DT_S / 2);
    CHECK_NEAR(half_way.east, 0.5 * sin((double)(before + now.lean_rad.x) / 2), 1e-5);
    CHECK(grass_blade_tip(&late, now, 0).east > grass_blade_tip(&prompt, now, 0).east);
}

/* every tuft the same */
static bool lawn_setup(Lawn *fixture) {
    if (!start_sown(fixture, LAWN)) {
        return false;
    }
    plant_evenly(&fixture->grass, FULL_LENGTH_CM, FULL_LENGTH_CM);
    return true;
}

static bool meadow_setup(Meadow *fixture) {
    return start_sown(fixture, MEADOW);
}

static void lawn_teardown(Lawn *fixture) {
    grass_shutdown(&fixture->grass);
    ground_shutdown(&fixture->grid);
    terrain_shutdown(&fixture->terrain);
}

static bool start_sown(Lawn *lawn, GroundRect extent) {
    clock_init(&lawn->clock);
    if (!terrain_init(&lawn->terrain, WORLD_POSTS, WORLD_POSTS) ||
        !ground_init(&lawn->grid, extent, &lawn->clock) ||
        !grass_init(&lawn->grass, &lawn->grid, SEED)) {
        return false;
    }
    grass_sow(&lawn->grass, &lawn->terrain);
    step(lawn, FOCUS, 1);
    return true;
}

static void plant_evenly(Grass *grass, uint8_t length_cm, uint8_t max_length_cm) {
    const size_t cells = (size_t)grass->grid->cols * (size_t)grass->grid->rows;
    memset(grass->species, GRASS_IMPERATA, cells);
    memset(grass->cover, 255, cells);
    memset(grass->length_cm, length_cm, cells);
    memset(grass->max_length_cm, max_length_cm, cells);
}

static void step(Lawn *lawn, Vec2 focus, int32_t steps) {
    for (int32_t i = 0; i < steps; i++) {
        clock_step(&lawn->clock);
        ground_step(&lawn->grid, focus, &lawn->clock);
        grass_step(&lawn->grass, SIM_DT_S);
    }
}

static float lean_x(const Lawn *lawn) {
    return grass_sway_at(&lawn->grass, PROBE).lean_rad.x;
}

/* how many steps until the probe passes upright */
static int32_t steps_to_upright(Lawn *lawn) {
    const bool leaned_east = lean_x(lawn) > 0;
    int32_t steps = 0;
    while ((lean_x(lawn) > 0) == leaned_east && steps < 600) {
        step(lawn, FOCUS, 1);
        steps++;
    }
    return steps;
}

/* of the probe, in the form that the integrator conserves without damping: the lean taken half a
 * step back, where the rate stands */
static double energy(const Lawn *lawn) {
    const double w = 2 * PI * FREQUENCY_HZ;
    const GrassSway sway = grass_sway_at(&lawn->grass, PROBE);
    const double vx = (double)sway.rate_rad_s.x, vy = (double)sway.rate_rad_s.y;
    const double x = (double)sway.lean_rad.x, y = (double)sway.lean_rad.y;
    return vx * vx + vy * vy + w * w * (x * x + y * y) - w * w * (x * vx + y * vy) / 60.0;
}

static int32_t cells_with(const Lawn *lawn, const uint8_t *field, uint8_t from, uint8_t to) {
    int32_t count = 0;
    for (int32_t i = 0; i < lawn->grid.cols * lawn->grid.rows; i++) {
        count += field[i] >= from && field[i] <= to;
    }
    return count;
}
