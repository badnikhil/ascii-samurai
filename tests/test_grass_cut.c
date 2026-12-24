/* A blade in the grass: what it cuts and how high, what it only pushes, what that costs it, and
 * what flies. The blade turns about a point of its own; which tufts it passes is worked out here
 * from distance and angle. */
#include "check.h"

#include <math.h>
#include <string.h>

#include "grass_blade.h"
#include "grass_cut.h"
#include "grass_fixture.h"
#include "sim.h"

#define SEED 21
#define WORLD_POSTS 96
#define BLADE_LONG_M 0.71f
#define STEPS 6 /* that the blow takes */
#define STEP_RAD 0.4f
#define SWEPT_RAD (STEPS * STEP_RAD)
#define FROM_RAD 0.3f
#define FAST_MPS 20.0f
#define PLENTY_J 1000.0f
#define STANDS_CM 60
#define FULL_CM 80

/* neither starts at the world's corner; east of the middle of the awake ground */
static const GroundRect LAWN = { 128, 96, 192, 144 };
static const Vec2 FOCUS = { 40.0f, 30.0f };
static const Vec3 HILT = { 40.3f, 30.2f, 0.2f };

typedef struct {
    Terrain terrain;
    SimClock clock;
    GroundGrid grid;
    Grass grass;
    Clippings clippings;
} Lawn;

typedef struct { /* a level blow round HILT */
    float height_m, tip_mps, energy_j;
    float tilt_rad; /* of the edge out of the way it goes; a quarter turn: flat */
} Blow;

typedef struct {
    float claimed_j, left_j;
    GrassMown told;
} Struck;

static bool lawn_setup(Lawn *fixture);
static void lawn_teardown(Lawn *fixture);
static BladeCut blow(Blow how, float from_rad);
static Struck strike(Lawn *lawn, Blow how);
static bool is_passed(GroundCell cell);
static int32_t length_cm(const Lawn *lawn, GroundCell cell);
static GroundCell cell_in_the_way(void);
static void leave_only(Lawn *lawn, GroundCell cell);
static bool start_meadow(Sim *sim);

FIXTURE(Lawn, lawn_setup, lawn_teardown)

#define EACH_CELL(cell)                                                       \
    for (GroundCell cell = { LAWN.ix0, LAWN.iy0 }; cell.iy < LAWN.iy1;        \
         cell = cell.ix + 1 < LAWN.ix1 ? (GroundCell){ cell.ix + 1, cell.iy } \
                                       : (GroundCell){ LAWN.ix0, cell.iy + 1 })

TEST_F(Lawn, level_blow_cuts_what_it_passes_and_nothing_else) {
    strike(fixture, (Blow){ .height_m = 0.2f, .tip_mps = FAST_MPS, .energy_j = PLENTY_J });
    int32_t passed = 0, wrong = 0;
    EACH_CELL(cell) {
        /* near the hilt the blade is too slow */
        const Vec2 at = ground_cell_centre(cell);
        const float out_m = hypotf(at.x - HILT.x, at.y - HILT.y);
        const bool is_cut =
            is_passed(cell) && FAST_MPS * out_m / BLADE_LONG_M > grass_cut_mps(0.2f / 0.6f, 0.6f);
        passed += is_cut;
        wrong += length_cm(fixture, cell) != (is_cut ? 20 : STANDS_CM);
    }
    CHECK(passed >= 6);
    CHECK_INT(wrong, 0);
}

TEST_F(Lawn, grass_shorter_than_the_cut_stays_as_it_is) {
    plant_evenly(&fixture->grass, 19, FULL_CM);
    const uint32_t before = grass_hash(&fixture->grass);
    const Struck cut =
        strike(fixture, (Blow){ .height_m = 0.2f, .tip_mps = FAST_MPS, .energy_j = PLENTY_J });
    CHECK_INT(grass_hash(&fixture->grass), before);
    CHECK_NEAR(cut.claimed_j, 0, 0);
}

/* 20 cm up on a shoot that leans 0.5 rad are 20 / cos 0.5 = 22.8 cm along it */
TEST_F(Lawn, leaning_grass_is_cut_along_its_own_length) {
    grass_pluck(&fixture->grass, (Vec2){ 0.3f, 0.4f });
    strike(fixture, (Blow){ .height_m = 0.2f, .tip_mps = FAST_MPS, .energy_j = PLENTY_J });
    int32_t cut = 0;
    EACH_CELL(cell) {
        if (length_cm(fixture, cell) != STANDS_CM) {
            CHECK_INT(length_cm(fixture, cell), 23);
            cut++;
        }
    }
    CHECK(cut >= 2);
}

/* sqrt(6 * 10 kJ/m2 / (800 kg/m3 * L)) at the tip */
TEST(speed_that_cuts_is_that_of_theory) {
    CHECK_REL(grass_cut_mps(1, 0.1f), 27.39, 1e-3);
    CHECK_REL(grass_cut_mps(1, 0.9f), 9.13, 1e-3);
    CHECK_REL(grass_cut_mps(0.5f, 0.9f), 4.56, 1e-3);
    CHECK_REL(grass_cut_mps(0.1f, 0.9f), 9.13 * 0.3, 1e-3); /* no easier further down */
}

static void check_only_pushes(Lawn *lawn, Blow how) {
    const Struck cut = strike(lawn, how);
    CHECK_NEAR(cut.claimed_j, 0, 0);
    CHECK_INT(lawn->clippings.made, 0);
    CHECK_NEAR(cut.told.energy_j, 0, 0);
    int32_t pushed = 0;
    EACH_CELL(cell) {
        CHECK_INT(length_cm(lawn, cell), STANDS_CM);
        const GrassSway sway = grass_sway_at(&lawn->grass, cell);
        CHECK(vec2_len(sway.lean_rad) == 0 || is_passed(cell));
        if (vec2_len(sway.rate_rad_s) > 0) { /* the way the blade goes there */
            const Vec2 at = vec2_sub(ground_cell_centre(cell), (Vec2){ HILT.x, HILT.y });
            CHECK(vec2_dot(sway.rate_rad_s, (Vec2){ -at.y, at.x }) > 0);
            CHECK(vec2_len(sway.rate_rad_s) < 8.01f);
            pushed++;
        }
    }
    CHECK(pushed >= 2);
}

TEST_F(Lawn, slow_blow_pushes_the_grass_aside) {
    check_only_pushes(fixture, (Blow){ .height_m = 0.4f, .tip_mps = 3, .energy_j = PLENTY_J });
}

TEST_F(Lawn, flat_blow_pushes_the_grass_aside) {
    check_only_pushes(fixture, (Blow){ .height_m = 0.4f,
                                       .tip_mps = FAST_MPS,
                                       .energy_j = PLENTY_J,
                                       .tilt_rad = PI_F / 2 });
}

/* fast enough across its edge both times: 10 of 20 m/s, where 7.5 cut */
TEST_F(Lawn, edge_that_is_turned_too_far_out_of_its_way_does_not_bite) {
    Blow how = { .height_m = 0.4f, .tip_mps = FAST_MPS, .energy_j = PLENTY_J };
    how.tilt_rad = PI_F / 3;
    check_only_pushes(fixture, how);
    how.tilt_rad = PI_F / 6;
    CHECK(strike(fixture, how).claimed_j > 0);
}

TEST_F(Lawn, blade_without_energy_pushes_the_grass_aside) {
    check_only_pushes(fixture, (Blow){ .height_m = 0.4f, .tip_mps = FAST_MPS });
}

/* One cell of Imperata: 700 / 16 shoots of 3 mm2 at 10 kJ/m2 are 1.3125 J. The tops take m v^2 / 8
 * on top of that, m what grass->mown says and v the blade's at that distance. */
TEST_F(Lawn, cut_costs_the_work_through_the_stems_and_the_push_of_the_tops) {
    const GroundCell cell = cell_in_the_way();
    leave_only(fixture, cell);
    const Struck cut =
        strike(fixture, (Blow){ .height_m = 0.2f, .tip_mps = FAST_MPS, .energy_j = PLENTY_J });
    const Vec2 at = ground_cell_centre(cell);
    const double v = (double)(FAST_MPS / BLADE_LONG_M * hypotf(at.x - HILT.x, at.y - HILT.y));
    const GrassMown mown = cut.told;
    CHECK_REL(mown.shoots, 700.0 / 16, 1e-4);
    CHECK_REL(cut.claimed_j, 1.3125 + (double)mown.kg * v * v / 8, 0.01);
    CHECK_NEAR(mown.energy_j, cut.claimed_j, 1e-5);
    CHECK_NEAR(mown.at.x, at.x, 1e-3);
    CHECK_NEAR(mown.at.y, at.y, 1e-3);
    CHECK_NEAR(mown.at.z, 0.2, 1e-3);
}

/* what is missing from the blades that are drawn is what flies */
TEST_F(Lawn, tops_that_fly_are_as_long_as_what_the_blades_lost) {
    const GroundCell cell = cell_in_the_way();
    leave_only(fixture, cell);
    strike(fixture, (Blow){ .height_m = 0.2f, .tip_mps = FAST_MPS, .energy_j = PLENTY_J });
    const int32_t made = (int32_t)fixture->clippings.made;
    REQUIRE(made >= GRASS_CELL_BLADES - 1 && made <= GRASS_CELL_BLADES);
    double flies_m = 0, lost_m = 0;
    for (int32_t nth = 0; nth < made; nth++) {
        const Clipping *piece = &fixture->clippings.pieces[nth];
        const Vec3 half = vec3_scale(piece->way, piece->length_m / 2);
        const GrassBlade was = grass_blade(SEED, cell, nth, grass_shoots(0.6f, 0.8f));
        const GrassBlade is = grass_blade(
            SEED, cell, nth, grass_shoots((float)length_cm(fixture, cell) * 0.01f, 0.8f));
        flies_m += (double)piece->length_m;
        lost_m += (double)(was.length_m - is.length_m);
        CHECK(vec3_sub(piece->at, half).z < 0.201f); /* its cut end, on a blade that leans */
        CHECK(vec3_sub(piece->at, half).z > 0.12f);
    }
    CHECK_NEAR(flies_m, lost_m, 1e-3);
}

TEST_F(Lawn, blade_stops_cutting_when_it_has_nothing_left_and_keeps_the_rest) {
    const Blow weak = { .height_m = 0.2f, .tip_mps = FAST_MPS, .energy_j = 8 };
    const Struck cut = strike(fixture, weak);
    CHECK(cut.claimed_j > 0);
    CHECK(cut.left_j > 0); /* all of it would mean that it sticks */
    int32_t passed = 0, cut_down = 0;
    EACH_CELL(cell) {
        passed += is_passed(cell);
        cut_down += length_cm(fixture, cell) < STANDS_CM;
    }
    CHECK(cut_down > 0 && cut_down < passed);
}

TEST_F(Lawn, cut_far_away_stays_in_the_hash_with_its_height) {
    const uint32_t before = fixture->grass.trail_hash;
    uint32_t after[2];
    for (int32_t i = 0; i < 2; i++) {
        plant_evenly(&fixture->grass, STANDS_CM, FULL_CM);
        leave_only(fixture, cell_in_the_way()); /* so that only the height differs */
        fixture->grass.trail_hash = before;
        strike(fixture, (Blow){ .height_m = 0.2f + 0.1f * (float)i,
                                .tip_mps = FAST_MPS,
                                .energy_j = PLENTY_J });
        after[i] = fixture->grass.trail_hash;
    }
    CHECK(after[0] != before && after[1] != before);
    CHECK(after[0] != after[1]);
}

/* played through the sim: she faces east */

/* Her draw cut passes over it, a metre up; the falling cut after it ends low, on her left. */
TEST(end_of_her_falling_cut_takes_the_grass_before_her_and_none_behind) {
    static Sim sim;
    REQUIRE(start_meadow(&sim));
    const Vec3 her = sim.world.ents[sim.hero_entity].pos;
    static uint8_t before[128 * 128 * 16];
    REQUIRE(sizeof before == (size_t)sim.ground.cols * (size_t)sim.ground.rows);
    memcpy(before, sim.grass.length_cm, sizeof before);
    uint32_t steps_cutting = 0;
    float shoots = 0;
    for (int32_t i = 0; i < 2 * SIM_HZ; i++) {
        Input in = input_neutral();
        in.pressed[ACT_ATTACK] = i == 0 || i == SIM_HZ / 2;
        sim_step(&sim, &in);
        steps_cutting += sim.grass.mown.energy_j > 0;
        shoots += sim.grass.mown.shoots;
        CHECK_NEAR(sim.sword.stuck_s, 0, 0);
    }
    int32_t ahead = 0, elsewhere = 0;
    for (int32_t i = 0; i < (int32_t)sizeof before; i++) {
        if (sim.grass.length_cm[i] == before[i]) {
            continue;
        }
        const Vec2 at =
            ground_cell_centre((GroundCell){ i % sim.ground.cols, i / sim.ground.cols });
        const Vec2 from_her = { at.x - her.x, at.y - her.y };
        const bool in_reach = vec2_len(from_her) < 2.0f && from_her.x > -0.3f;
        ahead += in_reach;
        elsewhere += !in_reach;
    }
    CHECK(ahead >= 2);
    CHECK_INT(elsewhere, 0);
    CHECK(steps_cutting >= 2 && steps_cutting < 25);
    CHECK(shoots > 0 && shoots < 300);
    CHECK(sim.clippings.made >= 2);
    sim_shutdown(&sim);
}

TEST(two_runs_of_a_cut_through_a_meadow_are_the_same) {
    uint32_t hash[2];
    for (int32_t run = 0; run < 2; run++) {
        static Sim sim;
        REQUIRE(start_meadow(&sim));
        for (int32_t i = 0; i < 2 * SIM_HZ; i++) {
            Input in = input_neutral();
            in.pressed[ACT_ATTACK] = i % 40 == 0;
            sim_step(&sim, &in);
        }
        hash[run] = sim_hash(&sim);
        sim_shutdown(&sim);
    }
    CHECK_INT(hash[0], hash[1]);
}

/* standing on guard she turns no grass over; carrying the sword along she pushes it */
TEST(sheathed_sword_leaves_the_grass_alone) {
    static Sim sim;
    REQUIRE(start_meadow(&sim));
    for (int32_t i = 0; i < SIM_HZ; i++) {
        Input in = input_neutral();
        in.move = (Vec2){ 1, 0 };
        sim_step(&sim, &in);
    }
    CHECK_INT(sim.clippings.made, 0);
    sim_shutdown(&sim);
}

static bool lawn_setup(Lawn *fixture) {
    clock_init(&fixture->clock);
    if (!terrain_init(&fixture->terrain, WORLD_POSTS, WORLD_POSTS) ||
        !ground_init(&fixture->grid, LAWN, &fixture->clock) ||
        !grass_init(&fixture->grass, &fixture->grid, SEED) ||
        !clippings_init(&fixture->clippings)) {
        return false;
    }
    plant_evenly(&fixture->grass, STANDS_CM, FULL_CM);
    fixture->grass.is_sown = true;
    ground_step(&fixture->grid, FOCUS, &fixture->clock);
    grass_step(&fixture->grass, SIM_DT_S);
    return true;
}

static void lawn_teardown(Lawn *fixture) {
    clippings_shutdown(&fixture->clippings);
    grass_shutdown(&fixture->grass);
    ground_shutdown(&fixture->grid);
    terrain_shutdown(&fixture->terrain);
}

static BladeCut blow(Blow how, float from_rad) {
    const Vec3 hilt = { HILT.x, HILT.y, how.height_m };
    const float to_rad = from_rad + STEP_RAD, mid = from_rad + STEP_RAD / 2;
    const Vec3 out[2] = { { cosf(from_rad), sinf(from_rad), 0 },
                          { cosf(to_rad), sinf(to_rad), 0 } };
    BladeWay way = { .vel_tip = { -how.tip_mps * sinf(mid), how.tip_mps * cosf(mid), 0 },
                     .energy_j = how.energy_j,
                     .dt_s = SIM_DT_S };
    const float ahead = cosf(how.tilt_rad), up = sinf(how.tilt_rad);
    way.edge_from = (Vec3){ -out[0].y * ahead, out[0].x * ahead, up };
    way.edge_to = (Vec3){ -out[1].y * ahead, out[1].x * ahead, up };
    blade_way_through(&way, &(BladeLine){ hilt, vec3_add(hilt, vec3_scale(out[0], BLADE_LONG_M)) },
                      &(BladeLine){ hilt, vec3_add(hilt, vec3_scale(out[1], BLADE_LONG_M)) });
    BladeCut cut;
    cut_along(&cut, &way);
    return cut;
}

/* What one step takes is missing in the next. `told` sums up what the grass told of each. */
static Struck strike(Lawn *lawn, Blow how) {
    Struck all = { .left_j = how.energy_j };
    for (int32_t step = 0; step < STEPS; step++) {
        how.energy_j = all.left_j;
        BladeCut cut = blow(how, FROM_RAD + (float)step * STEP_RAD);
        grass_step_cuts(&lawn->grass, &cut, &lawn->terrain, &lawn->clippings);
        const GrassMown mown = lawn->grass.mown;
        all.claimed_j += cut.claimed_j;
        all.left_j -= cut.claimed_j;
        all.told.energy_j += mown.energy_j;
        all.told.shoots += mown.shoots;
        all.told.kg += mown.kg;
        all.told.at = mown.energy_j > 0 ? mown.at : all.told.at;
    }
    return all;
}

static bool is_passed(GroundCell cell) {
    const Vec2 at = vec2_sub(ground_cell_centre(cell), (Vec2){ HILT.x, HILT.y });
    const float turn = atan2f(at.y, at.x);
    return vec2_len(at) < BLADE_LONG_M && turn > FROM_RAD && turn < FROM_RAD + SWEPT_RAD;
}

static int32_t length_cm(const Lawn *lawn, GroundCell cell) {
    return lawn->grass.length_cm[ground_index(&lawn->grid, cell.ix, cell.iy)];
}

static GroundCell cell_in_the_way(void) {
    const float turn = FROM_RAD + 2.5f * STEP_RAD;
    const GroundCell cell =
        ground_cell_of((Vec2){ HILT.x + 0.5f * cosf(turn), HILT.y + 0.5f * sinf(turn) });
    CHECK(is_passed(cell));
    return cell;
}

static void leave_only(Lawn *lawn, GroundCell cell) {
    memset(lawn->grass.cover, 0, (size_t)lawn->grid.cols * (size_t)lawn->grid.rows);
    lawn->grass.cover[ground_index(&lawn->grid, cell.ix, cell.iy)] = 255;
}

static bool start_meadow(Sim *sim) {
    if (!sim_init(sim, &(SimConfig){ .seed = SEED })) {
        return false;
    }
    plant_evenly(&sim->grass, 90, 90);
    sim->grass.is_sown = true;
    grass_fields_changed(&sim->grass);
    wind_set_mean(&sim->wind, (Vec2){ 0, 0 });
    const int32_t her = world_add_entity(&sim->world, (Vec3){ 64.1f, 63.4f, 0 }, 0.22f, 1.65f);
    sim_set_hero(sim, her);
    sim_place_hero(sim, (Vec2){ 64.1f, 63.4f });
    return true;
}
