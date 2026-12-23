#include "selftest.h"

#include <math.h>

#include "check.h"
#include "scene.h"
#include "sim.h"

#define TEST_SEED 7u
#define OTHER_SEED 8u
#define SCRIPT_STEPS 600
#define GAME_MINUTE_S 60.0
#define FLAT_X_M 10.0f /* a new sim's ground is level at z = 0 */
#define FLAT_Y_M 10.0f
#define BODY_RADIUS_M 0.3f
#define BODY_HEIGHT_M 1.7f
#define WALK_MPS 3.0f
#define RUN_MPS 6.0f
#define POSITION_TOLERANCE_M 0.01f
#define JUMP_TOLERANCE_M 1e-5f
/* the scene's script from (48, 64): 4 s east at a walk, 4 s north at a run, 2 s west at a walk */
#define SCRIPT_END_X_M (48.0f + 4 * WALK_MPS - 2 * WALK_MPS)
#define SCRIPT_END_Y_M (64.0f + 4 * RUN_MPS)
#define ZOOM_KEY_EVERY_STEPS 59 /* 11 presses in 600 steps: the run ends two zoom steps in */
#define VIEW_COLS 40
#define VIEW_ROWS 20
#define SMALL_POSTS 16 /* a 15 m square: enough ground for a body at (10, 10) */

static const SimConfig TEST_CONFIG = { .seed = TEST_SEED };

static int32_t test_new_sim_is_empty_at_step_zero(void);
static int32_t test_step_advances_time_by_one_fixed_step(void);
static int32_t test_hero_walks_and_runs_at_the_input_speed(void);
static int32_t test_jump_key_lifts_the_hero(void);
static int32_t test_input_moves_nothing_without_a_hero(void);
static int32_t test_set_hero_refuses_an_index_that_is_no_entity(void);
static int32_t test_scripted_hero_ends_where_the_script_leads(void);
static int32_t test_sim_hash_repeats_for_the_same_seed_and_script(void);
static int32_t test_sim_hash_differs_by_seed(void);
static int32_t test_sim_hash_differs_after_one_different_input(void);
static int32_t test_sim_hash_is_the_same_in_both_views_and_zooms(void);
static int32_t test_sim_hash_sees_a_change_in_every_part(void);
static int32_t test_each_seeded_system_hashes_apart_for_two_seeds(void);
static int32_t test_failed_init_leaves_a_zeroed_sim(void);
static int32_t test_shutdown_leaves_no_state(void);
static bool hash_moved(const Sim *sim, uint32_t *last_hash);
static int32_t add_hero_on_flat_ground(Sim *sim);
static void step_n(Sim *sim, const Input *in, int32_t steps);
static uint32_t sim_hash_after_script(uint32_t seed, int32_t run_at_step);
static uint32_t scene_sim_hash_after_script(ViewKind view, int32_t zoom_key_every_steps,
                                            ViewOut *draw_into);

int32_t test_sim_run(void) {
    return test_new_sim_is_empty_at_step_zero() + test_step_advances_time_by_one_fixed_step() +
           test_hero_walks_and_runs_at_the_input_speed() + test_jump_key_lifts_the_hero() +
           test_input_moves_nothing_without_a_hero() +
           test_set_hero_refuses_an_index_that_is_no_entity() +
           test_scripted_hero_ends_where_the_script_leads() +
           test_sim_hash_repeats_for_the_same_seed_and_script() + test_sim_hash_differs_by_seed() +
           test_sim_hash_differs_after_one_different_input() +
           test_sim_hash_is_the_same_in_both_views_and_zooms() +
           test_sim_hash_sees_a_change_in_every_part() +
           test_each_seeded_system_hashes_apart_for_two_seeds() +
           test_failed_init_leaves_a_zeroed_sim() + test_shutdown_leaves_no_state();
}

static int32_t test_new_sim_is_empty_at_step_zero(void) {
    int32_t failures = 0;
    Sim sim;
    if (!sim_init(&sim, &TEST_CONFIG)) {
        CHECK(false, "sim_init");
        return failures;
    }
    CHECK(sim_step_count(&sim) == 0 && sim_time_s(&sim) == 0.0, "a new sim is at step 0, 0 s");
    CHECK(sim_seed(&sim) == TEST_SEED, "a new sim remembers its seed");
    CHECK(sim.world.nents == 0 && sim.hero_entity == SIM_NO_HERO, "a new sim has no bodies");
    CHECK(sim.terrain.posts_x == SIM_TERRAIN_POSTS_X &&
              sim.terrain.posts_y == SIM_TERRAIN_POSTS_Y &&
              terrain_height(&sim.terrain, FLAT_X_M, FLAT_Y_M) == 0,
          "a new sim owns flat ground of the stand-in size");
    CHECK(sim.world.terrain == &sim.terrain, "and its world stands on that ground");
    CHECK(sim.clock.day_of_year == CLOCK_START_DAY_OF_YEAR && clock_hour(&sim.clock) == 6.0f,
          "a new sim starts at 06:00 on the solstice");
    sim_shutdown(&sim);
    return failures;
}

static int32_t test_step_advances_time_by_one_fixed_step(void) {
    int32_t failures = 0;
    Sim sim;
    if (!sim_init(&sim, &TEST_CONFIG)) {
        CHECK(false, "sim_init");
        return failures;
    }
    Input idle = { 0 };
    sim_step(&sim, &idle);
    CHECK(sim_step_count(&sim) == 1, "one step is counted once");
    step_n(&sim, &idle, SIM_HZ - 1);
    CHECK(sim_time_s(&sim) == 1.0, "SIM_HZ steps are exactly one simulated second");
    CHECK(sim.clock.day_s == CLOCK_START_DAY_S + GAME_MINUTE_S,
          "and one game minute on the calendar at the default time scale");
    sim_shutdown(&sim);
    return failures;
}

static int32_t test_hero_walks_and_runs_at_the_input_speed(void) {
    int32_t failures = 0;
    Sim sim;
    if (!sim_init(&sim, &TEST_CONFIG)) {
        CHECK(false, "sim_init");
        return failures;
    }
    int32_t hero = add_hero_on_flat_ground(&sim);
    Input east = { .move = { 1, 0 } };
    step_n(&sim, &east, SIM_HZ);
    CHECK(fabsf(sim.world.ents[hero].pos.x - (FLAT_X_M + WALK_MPS)) < POSITION_TOLERANCE_M,
          "1 s of walking east covers 3 m");
    Input north_run = { .move = { 0, 1 }, .run = true };
    step_n(&sim, &north_run, SIM_HZ);
    CHECK(fabsf(sim.world.ents[hero].pos.y - (FLAT_Y_M + RUN_MPS)) < POSITION_TOLERANCE_M,
          "1 s of running north covers 6 m");
    CHECK(fabsf(sim.world.ents[hero].pos.x - (FLAT_X_M + WALK_MPS)) < POSITION_TOLERANCE_M,
          "and no further east");
    sim_shutdown(&sim);
    return failures;
}

static int32_t test_jump_key_lifts_the_hero(void) {
    int32_t failures = 0;
    Sim sim;
    if (!sim_init(&sim, &TEST_CONFIG)) {
        CHECK(false, "sim_init");
        return failures;
    }
    int32_t hero = add_hero_on_flat_ground(&sim);
    Input idle = { 0 }, jump = { 0 };
    jump.pressed[ACT_PRIMARY] = true;
    sim_step(&sim, &idle); /* lands: only a grounded body can jump */
    sim_step(&sim, &jump);
    float one_step_rise_m = (JUMP_MPS - GRAVITY_MPS2 * SIM_DT_S) * SIM_DT_S;
    CHECK(fabsf(sim.world.ents[hero].pos.z - one_step_rise_m) < JUMP_TOLERANCE_M,
          "the step with the jump key rises (v - g dt) dt");
    sim_shutdown(&sim);
    return failures;
}

static int32_t test_input_moves_nothing_without_a_hero(void) {
    int32_t failures = 0;
    Sim sim;
    if (!sim_init(&sim, &TEST_CONFIG)) {
        CHECK(false, "sim_init");
        return failures;
    }
    Vec3 start = { FLAT_X_M, FLAT_Y_M, 0 };
    int32_t body = world_add_entity(&sim.world, start, BODY_RADIUS_M, BODY_HEIGHT_M);
    Input east_jump = { .move = { 1, 0 } };
    east_jump.pressed[ACT_PRIMARY] = true;
    step_n(&sim, &east_jump, SIM_HZ);
    const Vec3 end = sim.world.ents[body].pos;
    CHECK(end.x == start.x && end.y == start.y, "a body that is not the hero does not walk");
    CHECK(end.z < JUMP_TOLERANCE_M, "and does not jump");
    CHECK(sim_step_count(&sim) == SIM_HZ, "the steps still count");
    sim_shutdown(&sim);
    return failures;
}

static int32_t test_set_hero_refuses_an_index_that_is_no_entity(void) {
    int32_t failures = 0;
    Sim sim;
    if (!sim_init(&sim, &TEST_CONFIG)) {
        CHECK(false, "sim_init");
        return failures;
    }
    sim_set_hero(&sim, 0);
    CHECK(sim.hero_entity == SIM_NO_HERO, "index 0 of an empty world is no hero");
    int32_t hero = add_hero_on_flat_ground(&sim);
    CHECK(sim.hero_entity == hero, "an existing entity becomes the hero");
    sim_set_hero(&sim, hero + 1);
    CHECK(sim.hero_entity == SIM_NO_HERO, "one past the last entity is no hero");
    sim_set_hero(&sim, -3);
    CHECK(sim.hero_entity == SIM_NO_HERO, "a negative index is no hero");
    sim_shutdown(&sim);
    return failures;
}

/* the determinism tests below would pass on a sim that never moved: this one would not */
static int32_t test_scripted_hero_ends_where_the_script_leads(void) {
    int32_t failures = 0;
    Scene scene;
    if (!scene_init(&scene, &TEST_CONFIG, VIEW_TOPDOWN, 8.0f)) {
        CHECK(false, "scene_init");
        return failures;
    }
    Input in = { 0 };
    for (int32_t i = 0; i < SCRIPT_STEPS; i++) {
        scene_script(&in, sim_step_count(&scene.sim));
        scene_step(&scene, &in);
    }
    const Vec3 end = scene.sim.world.ents[scene.marker].pos;
    CHECK(fabsf(end.x - SCRIPT_END_X_M) < POSITION_TOLERANCE_M &&
              fabsf(end.y - SCRIPT_END_Y_M) < POSITION_TOLERANCE_M,
          "600 scripted steps end at (54, 88)");
    scene_shutdown(&scene);
    return failures;
}

static int32_t test_sim_hash_repeats_for_the_same_seed_and_script(void) {
    int32_t failures = 0;
    const int32_t never = -1;
    CHECK(sim_hash_after_script(TEST_SEED, never) == sim_hash_after_script(TEST_SEED, never),
          "the same seed and script give the same sim hash");
    return failures;
}

static int32_t test_sim_hash_differs_by_seed(void) {
    int32_t failures = 0;
    const int32_t never = -1;
    CHECK(sim_hash_after_script(TEST_SEED, never) != sim_hash_after_script(OTHER_SEED, never),
          "another seed gives another sim hash");
    return failures;
}

static int32_t test_sim_hash_differs_after_one_different_input(void) {
    int32_t failures = 0;
    const int32_t never = -1, at_step_100 = 100;
    CHECK(sim_hash_after_script(TEST_SEED, never) != sim_hash_after_script(TEST_SEED, at_step_100),
          "one step of running where the script walks changes the sim hash");
    return failures;
}

static int32_t test_sim_hash_is_the_same_in_both_views_and_zooms(void) {
    int32_t failures = 0;
    const int32_t never = 0;
    ViewOut out;
    if (!view_out_init(&out, VIEW_COLS, VIEW_ROWS)) {
        CHECK(false, "view_out_init");
        return failures;
    }
    uint32_t topdown_undrawn = scene_sim_hash_after_script(VIEW_TOPDOWN, never, NULL);
    uint32_t side_zooming_drawn =
        scene_sim_hash_after_script(VIEW_SIDE, ZOOM_KEY_EVERY_STEPS, &out);
    CHECK(topdown_undrawn == side_zooming_drawn,
          "the view, the zoom and drawing every step leave the sim hash alone");
    view_out_free(&out);
    return failures;
}

/* one change per entry of sim_hash, in the slots of sim.c: a system left out of the hash fails
 * its line here */
static int32_t test_sim_hash_sees_a_change_in_every_part(void) {
    int32_t failures = 0;
    Sim sim;
    if (!sim_init_with_terrain(&sim, &TEST_CONFIG, SMALL_POSTS, SMALL_POSTS)) {
        CHECK(false, "sim_init_with_terrain");
        return failures;
    }
    int32_t hero = add_hero_on_flat_ground(&sim);
    uint32_t hash = sim_hash(&sim);
    sim.seed++;
    CHECK(hash_moved(&sim, &hash), "sim_hash sees the seed");
    /*  0 terrain */
    sim.terrain.height[0] += 1.0f;
    CHECK(hash_moved(&sim, &hash), "sim_hash sees the terrain");
    /*  1 clock and calendar */
    sim.clock.day_s += 1.0;
    CHECK(hash_moved(&sim, &hash), "sim_hash sees the clock");
    /*  2 sky */
    /*  3 atmosphere, clouds */
    /*  4 wind field */
    /*  5 agents decide */
    sim.hero_entity = SIM_NO_HERO;
    CHECK(hash_moved(&sim, &hash), "sim_hash sees which entity is the hero");
    /*  6 bodies */
    sim.world.ents[hero].pos.x += 1.0f;
    CHECK(hash_moved(&sim, &hash), "sim_hash sees the bodies");
    /*  7 hero body */
    /*  8 vegetation */
    /*  9 precipitation */
    /* 10 water */
    /* 11 ground */
    /* 12 fire */
    /* 13 objects */
    /* 14 particles */
    /* 15 light sources */
    sim_shutdown(&sim);
    return failures;
}

/* sim_hash holds the raw seed, so it cannot show that a system uses its seed: its own hash can */
static int32_t test_each_seeded_system_hashes_apart_for_two_seeds(void) {
    int32_t failures = 0;
    Sim a, b;
    bool made =
        sim_init_with_terrain(&a, &(SimConfig){ .seed = TEST_SEED }, SMALL_POSTS, SMALL_POSTS);
    made =
        sim_init_with_terrain(&b, &(SimConfig){ .seed = OTHER_SEED }, SMALL_POSTS, SMALL_POSTS) &&
        made;
    if (made) {
        CHECK(world_hash(&a.world) != world_hash(&b.world), "the world takes the sim's seed");
        CHECK(terrain_hash(&a.terrain) == terrain_hash(&b.terrain) &&
                  clock_hash(&a.clock) == clock_hash(&b.clock),
              "the unseeded systems are the same for both seeds");
    } else {
        CHECK(false, "sim_init_with_terrain");
    }
    sim_shutdown(&a);
    sim_shutdown(&b);
    return failures;
}

/* prints terrain_init's refusal on stderr: that line in the test output is expected */
static int32_t test_failed_init_leaves_a_zeroed_sim(void) {
    int32_t failures = 0;
    Sim sim;
    bool made = sim_init_with_terrain(&sim, &TEST_CONFIG, SMALL_POSTS, 1);
    CHECK(!made, "a sim on ground one post deep is refused");
    CHECK(sim_seed(&sim) == 0 && sim.terrain.height == NULL && sim.clock.day_of_year == 0,
          "a failed init leaves the sim zeroed, holding nothing");
    sim_shutdown(&sim); /* and shutting it down is harmless */
    return failures;
}

static int32_t test_shutdown_leaves_no_state(void) {
    int32_t failures = 0;
    Sim sim;
    if (!sim_init(&sim, &TEST_CONFIG)) {
        CHECK(false, "sim_init");
        return failures;
    }
    add_hero_on_flat_ground(&sim);
    sim_shutdown(&sim);
    CHECK(sim.world.nents == 0 && sim_step_count(&sim) == 0 && sim.terrain.height == NULL,
          "a shut-down sim holds nothing");
    sim_shutdown(&sim); /* a second shutdown must be harmless */
    return failures;
}

static int32_t add_hero_on_flat_ground(Sim *sim) {
    Vec3 start = { FLAT_X_M, FLAT_Y_M, 0 };
    int32_t hero = world_add_entity(&sim->world, start, BODY_RADIUS_M, BODY_HEIGHT_M);
    sim_set_hero(sim, hero);
    return hero;
}

static void step_n(Sim *sim, const Input *in, int32_t steps) {
    for (int32_t i = 0; i < steps; i++) {
        sim_step(sim, in);
    }
}

/* run_at_step: the one step on which the hero runs whatever the script says; -1 for never */
static uint32_t sim_hash_after_script(uint32_t seed, int32_t run_at_step) {
    Sim sim;
    if (!sim_init(&sim, &(SimConfig){ .seed = seed })) {
        return 0;
    }
    add_hero_on_flat_ground(&sim);
    Input in = { 0 };
    for (int32_t i = 0; i < SCRIPT_STEPS; i++) {
        scene_script(&in, sim_step_count(&sim));
        in.run = in.run || i == run_at_step;
        sim_step(&sim, &in);
    }
    uint32_t hash = sim_hash(&sim);
    sim_shutdown(&sim);
    return hash;
}

/* zoom_key_every_steps 0 never zooms; draw_into NULL never draws */
static uint32_t scene_sim_hash_after_script(ViewKind view, int32_t zoom_key_every_steps,
                                            ViewOut *draw_into) {
    Scene scene;
    if (!scene_init(&scene, &TEST_CONFIG, view, 8.0f)) {
        return 0;
    }
    Input in = { 0 };
    for (int32_t i = 0; i < SCRIPT_STEPS; i++) {
        scene_script(&in, sim_step_count(&scene.sim));
        in.pressed[ACT_ZOOM] = zoom_key_every_steps && i % zoom_key_every_steps == 0;
        scene_step(&scene, &in);
        if (draw_into) {
            scene_draw(&scene, 0.5f, draw_into);
        }
    }
    uint32_t hash = sim_hash(&scene.sim);
    scene_shutdown(&scene);
    return hash;
}

static bool hash_moved(const Sim *sim, uint32_t *last_hash) {
    uint32_t hash = sim_hash(sim);
    bool moved = hash != *last_hash;
    *last_hash = hash;
    return moved;
}
