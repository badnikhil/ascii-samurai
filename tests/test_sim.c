#include "check.h"

#include <math.h>
#include <stdio.h>

#include <stddef.h>

#include "grass_fixture.h"
#include "grass_sow.h"
#include "grass_trail.h"
#include "physics_constants.h"
#include "scene.h"
#include "sim.h"

#define TEST_SEED 7u
#define OTHER_SEED 8u
#define SCRIPT_STEPS 600
#define NEVER (-1)
#define GAME_MINUTE_S 60.0
#define FLAT_X_M 10.0f /* a new sim's ground is level at z = 0 */
#define FLAT_Y_M 11.0f
#define TILE_MIDDLE_X_M 10.0f /* where the awake ground moves on by a tile */
#define BODY_RADIUS_M 0.3f
#define BODY_HEIGHT_M 1.7f
#define ARM_M (BODY_RADIUS_M + STONE_RADIUS_M + 0.01f) /* where a thrown stone leaves her */
/* faster than she is, so that the walks are short: at the settled speeds she loses to the slopes */
#define BRISK_PACE ((HeroPace){ 3, 6, 0 })
#define JUMP_TOLERANCE_M 1e-5f
/* the scene's script from (48, 64): 4 s east at a walk, 4 s north at a run, 2
 * s west at a walk. Less what she needs to get going, more what she needs to stop. */
#define SCRIPT_END_X_M (48.0f + 2 * 1.35f)
#define SCRIPT_END_Y_M (64.0f + 4 * 4.5f)
#define SCRIPT_TOLERANCE_M 3.0f
#define ZOOM_KEY_EVERY_STEPS 59 /* 11 presses in 600 steps: the run ends two zoom steps in */
#define CELLS_PER_METRE 8.0f
#define VIEW_COLS 40
#define VIEW_ROWS 20
#define DRAW_ALPHA 0.5f
#define COLS_OF_WAY 12 /* of the cells that she walks over */
#define ROWS_OF_WAY 5
#define SMALL_POSTS_X 24 /* enough ground for every walk below */
#define SMALL_POSTS_Y 20

static const SimConfig TEST_CONFIG = { .seed = TEST_SEED };

typedef struct {
    Sim sim, other_seed;
} SmallSims;

static bool small_sims_setup(SmallSims *fixture);
static void small_sims_teardown(SmallSims *fixture);
static bool hash_moved(const Sim *sim, uint32_t *last_hash);
static int32_t add_hero_on_flat_ground(Sim *sim);
static const Entity *add_hero_at_the_deep_water(Sim *sim);
static void step_n(Sim *sim, const Input *in, int32_t steps);
static uint32_t sim_hash_after_script(int32_t run_at_step);
static uint32_t scene_sim_hash_after_script(ViewKind view, int32_t zoom_key_every_steps,
                                            ViewOut *draw_into);
static double most_lying(const Grass *grass);
static void walker_in_calm_grass(Sim *sim, Vec2 at, uint8_t length_cm);

FIXTURE(SmallSims, small_sims_setup, small_sims_teardown)

TEST(new_sim_is_empty_at_step_zero_on_flat_ground) {
    Sim sim;
    REQUIRE(sim_init(&sim, &TEST_CONFIG));
    CHECK_INT(sim_step_count(&sim), 0);
    CHECK_NEAR(sim_time_s(&sim), 0.0, 0.0);
    CHECK_INT(sim_seed(&sim), TEST_SEED);
    CHECK_INT(sim.world.nents, 0);
    CHECK_INT(sim.hero_entity, SIM_NO_HERO);
    CHECK_INT(sim.terrain.posts_x, SIM_TERRAIN_POSTS_X);
    CHECK_INT(sim.terrain.posts_y, SIM_TERRAIN_POSTS_Y);
    CHECK_NEAR(terrain_height(&sim.terrain, FLAT_X_M, FLAT_Y_M), 0.0, 0.0);
    CHECK_INT(sim_clock(&sim)->day_of_year, CLOCK_START_DAY_OF_YEAR);
    CHECK_NEAR(clock_hour(sim_clock(&sim)), 6.0, 0.0);
    sim_shutdown(&sim);
}

TEST_F(SmallSims, step_advances_time_by_one_fixed_step) {
    Sim *sim = &fixture->sim;
    Input idle = { 0 };
    sim_step(sim, &idle);
    CHECK_INT(sim_step_count(sim), 1);
    step_n(sim, &idle, SIM_HZ - 1);
    CHECK_NEAR(sim_time_s(sim), 1.0, 0.0);
    CHECK_NEAR(sim->clock.day_s, CLOCK_START_DAY_S + GAME_MINUTE_S, 0.0);
}

TEST_F(SmallSims, hero_walks_and_runs_at_her_pace) {
    Sim *sim = &fixture->sim;
    const Entity *hero = &sim->world.ents[add_hero_on_flat_ground(sim)];
    Input east = { .move = { 1, 0 } };
    step_n(sim, &east, 2 * SIM_HZ);
    CHECK_NEAR(hero->vel.x, HERO_WALK_MPS, 1e-3);
    sim_set_hero_pace(sim, (HeroPace){ 1, 3, 0 });
    Input north_run = { .move = { 0, 1 }, .held[ACT_RUN] = true };
    step_n(sim, &north_run, 2 * SIM_HZ);
    CHECK_NEAR(hero->vel.y, 3, 0.05);
    CHECK_NEAR(hero->vel.x, 0, 0.02);
}

/* also the test of the step order: with the gait before the bodies she would be a step behind */
TEST_F(SmallSims, her_body_goes_with_the_hero_and_faces_where_she_went) {
    Sim *sim = &fixture->sim;
    const Entity *hero = &sim->world.ents[add_hero_on_flat_ground(sim)];
    const Skeleton *body = &sim->gait.body;
    step_n(sim, &(Input){ .move = { 0, 1 }, .held[ACT_RUN] = true }, SIM_HZ);
    CHECK_NEAR(body->joint[JOINT_PELVIS].y, hero->pos.y, 1e-4);
    step_n(sim, &(Input){ 0 }, 2 * SIM_HZ);
    CHECK_NEAR(body->chest.fwd.y, 1, 0.01);
    sim->world.ents[sim->hero_entity].vel.x = -1; /* a shove, no way to go */
    step_n(sim, &(Input){ 0 }, SIM_HZ);
    CHECK_NEAR(body->chest.fwd.y, 1, 0.01);
    sim_place_hero(sim, (Vec2){ 5, 6 });
    CHECK_NEAR(body->joint[JOINT_ANKLE + SIDE_LEFT].y, 6, 0.2);
    CHECK_NEAR(body->prev[JOINT_HEAD].x, 5, 0.1);
    CHECK_NEAR(body->chest.fwd.y, 1, 0.01);
}

/* also the test of the step order: with the bodies before the input the rise comes a step late */
TEST_F(SmallSims, step_with_the_jump_key_already_lifts_the_hero) {
    Sim *sim = &fixture->sim;
    const Entity *hero = &sim->world.ents[add_hero_on_flat_ground(sim)];
    Input idle = { 0 }, jump = { 0 };
    jump.pressed[ACT_JUMP] = true;
    sim_step(sim, &idle); /* lands: only a grounded body can jump */
    sim_step(sim, &jump);
    CHECK_NEAR(hero->pos.z, (JUMP_MPS - GRAVITY_MPS2 * SIM_DT_S) * SIM_DT_S, JUMP_TOLERANCE_M);
}

/* on the step the key is let go, along the aim and as hard as it was charged */
TEST_F(SmallSims, letting_go_of_the_throw_key_throws_one_stone) {
    Sim *sim = &fixture->sim;
    add_hero_on_flat_ground(sim);
    Input charging = { .aim = { 0, -1 }, .held[ACT_THROW] = true, .throw_charge_s = 0.5f };
    charging.pressed[ACT_THROW] = true;
    sim_step(sim, &charging);
    CHECK_INT(sim->stones.thrown, 0);
    Input let_go = { .aim = { 0, -1 }, .throw_charge_s = 1 };
    let_go.released[ACT_THROW] = true;
    sim_step(sim, &let_go);
    CHECK_INT(sim->stones.thrown, 1);
    const float full_charge_mps = 12;
    CHECK_NEAR(sim->bodies.vel_y[sim->stones.ids[0]], -full_charge_mps / sqrtf(2), 1e-2);
    CHECK_NEAR(sim->bodies.vel_x[sim->stones.ids[0]], 0, 0);
    /* it already flies on the step it is let go, so what is drawn next has moved */
    CHECK_NEAR(sim->bodies.pos_y[sim->stones.ids[0]],
               FLAT_Y_M - ARM_M - full_charge_mps / sqrtf(2) * SIM_DT_S, 1e-3);
}

/* a stone takes the thrower's velocity, and one who pushes against the edge has none */
TEST_F(SmallSims, throw_while_pushing_against_the_edge_is_no_harder) {
    Sim *sim = &fixture->sim;
    Entity *hero = &sim->world.ents[add_hero_on_flat_ground(sim)];
    const float tap_mps = 4 / sqrtf(2);
    Input west = { .move = { -1, 0 }, .aim = { -1, 0 }, .held[ACT_RUN] = true };
    hero->pos.x = 1;
    step_n(sim, &west, SIM_HZ);
    west.released[ACT_THROW] = true;
    sim_step(sim, &west);
    CHECK_NEAR(sim->bodies.vel_x[sim->stones.ids[0]], -tap_mps, 1e-2);
    Input east = { .move = { 1, 0 }, .aim = { 1, 0 } }; /* away from the edge it counts again */
    step_n(sim, &east, 2 * SIM_HZ);
    east.released[ACT_THROW] = true;
    sim_step(sim, &east);
    CHECK_NEAR(sim->bodies.vel_x[sim->stones.ids[1]], HERO_WALK_MPS + tap_mps, 1e-2);
}

/* she is solid for the stones: one thrown at her chest at 8 m/s does not come out behind her. It
 * comes back at (m - 0.1 M) / (M + m) of that. */
TEST_F(SmallSims, a_stone_that_hits_the_hero_does_not_pass_through_her) {
    Sim *sim = &fixture->sim;
    const Entity *hero = &sim->world.ents[add_hero_on_flat_ground(sim)];
    const Vec3 at_chest = { FLAT_X_M - 1, FLAT_Y_M, 1.3f };
    REQUIRE(stones_add(&sim->stones, &sim->bodies, at_chest, (Vec3){ 8, 0, 0 }));
    const BodyId stone = sim->stones.ids[0];
    const Input idle = input_neutral();
    step_n(sim, &idle, 20);
    CHECK_NEAR(sim->bodies.vel_x[stone], 8 * (1.4f - 5.5f) / 56.4f, 5e-3); /* less the drag */
    step_n(sim, &idle, 2 * SIM_HZ);
    CHECK(sim->bodies.pos_x[stone] < hero->pos.x - BODY_RADIUS_M - STONE_RADIUS_M + 1e-3f);
}

/* also a test of the step order: with the bodies before the world she would be a step behind */
TEST_F(SmallSims, the_body_the_stones_meet_is_where_the_hero_is) {
    Sim *sim = &fixture->sim;
    const Entity *hero = &sim->world.ents[add_hero_on_flat_ground(sim)];
    step_n(sim, &(Input){ .move = { 1, 0 } }, 30);
    Vec3 body = bodies_pos_at(&sim->bodies, sim->hero_body, 1);
    CHECK_NEAR(body.x, hero->pos.x, 1e-5);
    CHECK_NEAR(body.z, hero->pos.z + BODY_RADIUS_M, 1e-5);
    CHECK_NEAR(sim->bodies.vel_x[sim->hero_body], hero->vel.x, 1e-3);
    CHECK(hero->vel.x > 1);
    sim_place_hero(sim, (Vec2){ 5, 6 }); /* at once: nothing in between is hit */
    sim_step(sim, &(Input){ 0 });
    CHECK_NEAR(sim->bodies.pos_x[sim->hero_body], 5, 1e-5);
    CHECK_NEAR(sim->bodies.vel_x[sim->hero_body], 0, 0);
}

/* A stone turning at 20 rad/s hits her chest: her friction, 0.5, is ample to stop the slip of 1
 * m/s, so the ball leaves sideways at 2/7 of it, less what rolling resistance takes. Without
 * friction it would come straight back. */
TEST_F(SmallSims, a_turning_stone_glances_off_her_clothes) {
    Sim *sim = &fixture->sim;
    add_hero_on_flat_ground(sim);
    const Vec3 at_chest = { FLAT_X_M - 0.5f, FLAT_Y_M, 1.2f };
    REQUIRE(stones_add(&sim->stones, &sim->bodies, at_chest, (Vec3){ 9, 0, 0 }));
    const BodyId stone = sim->stones.ids[0];
    sim->bodies.spin_z[stone] = 20;
    step_n(sim, &(Input){ 0 }, 2);
    const float grips_mps = 20 * STONE_RADIUS_M * 2 / 7;
    CHECK(fabsf(sim->bodies.vel_y[stone]) > 0.7f * grips_mps);
    CHECK(fabsf(sim->bodies.vel_y[stone]) <= grips_mps);
}

/* a stone asleep on her head does not stay in the air when a place key takes her away */
TEST_F(SmallSims, what_lay_on_the_hero_falls_when_she_is_placed_elsewhere) {
    Sim *sim = &fixture->sim;
    add_hero_on_flat_ground(sim);
    sim_step(sim, &(Input){ 0 });
    const Vec3 on_head = { FLAT_X_M, FLAT_Y_M, BODY_HEIGHT_M + STONE_RADIUS_M };
    REQUIRE(stones_add(&sim->stones, &sim->bodies, on_head, (Vec3){ 0, 0, 0 }));
    const BodyId stone = sim->stones.ids[0];
    step_n(sim, &(Input){ 0 }, 2 * SIM_HZ);
    REQUIRE(sim->bodies.flags[stone] & BODY_ASLEEP);
    REQUIRE(sim->bodies.pos_z[stone] > BODY_HEIGHT_M);
    sim_place_hero(sim, (Vec2){ 5, 5 });
    step_n(sim, &(Input){ 0 }, 2 * SIM_HZ);
    CHECK_NEAR(sim->bodies.pos_z[stone], STONE_RADIUS_M, 1e-4);
}

TEST_F(SmallSims, a_post_stops_the_hero_and_her_throw) {
    Sim *sim = &fixture->sim;
    const Entity *hero = &sim->world.ents[add_hero_on_flat_ground(sim)];
    Shape post = shape_post((Vec3){ FLAT_X_M + 2, FLAT_Y_M, 0 }, 0.15f, 3);
    colliders_add(&sim->colliders, &post, &SURFACE_WOOD);
    step_n(sim, &(Input){ .move = { 1, 0 }, .held[ACT_RUN] = true }, 2 * SIM_HZ);
    CHECK_NEAR(hero->pos.x, FLAT_X_M + 2 - 0.15f - BODY_RADIUS_M, 1e-3);
    Input let_go = { .aim = { 1, 0 }, .throw_charge_s = 1 };
    let_go.released[ACT_THROW] = true;
    sim_step(sim, &let_go);
    step_n(sim, &(Input){ 0 }, 3 * SIM_HZ);
    CHECK(sim->bodies.pos_x[sim->stones.ids[0]] < FLAT_X_M + 2);
}

TEST_F(SmallSims, throw_key_without_a_hero_throws_nothing) {
    Input let_go = { .aim = { 1, 0 } };
    let_go.released[ACT_THROW] = true;
    sim_step(&fixture->sim, &let_go);
    CHECK_INT(fixture->sim.stones.thrown, 0);
}

/* also a test of the step order: the hero crosses the middle of a tile in this one step (the first
 * step of a walk is 1.5 mm), so with
 * the ground before the clock or the bodies it would be a step behind */
TEST_F(SmallSims, awake_ground_follows_the_clock_and_the_hero_in_the_same_step) {
    Sim *sim = &fixture->sim;
    const Entity *hero = &sim->world.ents[add_hero_on_flat_ground(sim)];
    sim_place_hero(sim, (Vec2){ TILE_MIDDLE_X_M - 5e-4f, FLAT_Y_M });
    const int32_t west_before = ground_active_rect((Vec2){ hero->pos.x, hero->pos.y }).ix0;
    sim_step(sim, &(Input){ .move = { 1, 0 } });
    CHECK_INT(sim->ground.active.ix0, west_before + GROUND_TILE_CELLS);
    CHECK_NEAR(sim->ground.calendar_day, clock_calendar_day(sim_clock(sim)), 0.0);
}

/* wind, then the lean it holds, then the sway: grass at rest has moved after one step */
TEST_F(SmallSims, wind_moves_the_grass_in_the_same_step) {
    Sim *sim = &fixture->sim;
    plant_evenly(&sim->grass, 60, 60);
    sim->grass.is_sown = true;
    wind_set_mean(&sim->wind, (Vec2){ 9, 0 });
    sim_step(sim, &(Input){ 0 });
    const GroundCell middle = { SMALL_POSTS_X * 2, SMALL_POSTS_Y * 2 };
    CHECK(grass_sway_at(&sim->grass, middle).lean_rad.x > 0);
}

/* the grass after the ground, or its sway would lag a tile behind the hero */
TEST_F(SmallSims, sway_of_the_grass_follows_the_awake_ground_in_the_same_step) {
    Sim *sim = &fixture->sim;
    grass_sow(&sim->grass, sim_land(sim));
    add_hero_on_flat_ground(sim);
    const Input idle = { 0 };
    sim_step(sim, &idle);
    CHECK_INT(sim->grass.sway_rect.ix0, sim->ground.active.ix0);
    CHECK_INT(sim->grass.sway_rect.iy1, sim->ground.active.iy1);
    const Vec2 lean = { 0.5f, 0 };
    grass_pluck(&sim->grass, lean);
    sim_step(sim, &idle);
    const GroundCell middle = { SMALL_POSTS_X * 2, SMALL_POSTS_Y * 2 };
    CHECK(grass_sway_at(&sim->grass, middle).lean_rad.x < lean.x);
}

TEST_F(SmallSims, awake_ground_without_a_hero_is_the_middle_of_the_map) {
    Sim *sim = &fixture->sim;
    sim_step(sim, &(Input){ 0 });
    const GroundRect middle = ground_active_rect((Vec2){ SMALL_POSTS_X / 2, SMALL_POSTS_Y / 2 });
    CHECK_INT(sim->ground.active.ix0, middle.ix0);
    CHECK_INT(sim->ground.active.iy0, middle.iy0);
}

TEST(ground_grid_covers_the_terrain_in_whole_tiles) {
    Sim sim;
    REQUIRE(sim_init_with_terrain(&sim, &TEST_CONFIG, 21, 16));
    CHECK_INT(sim.ground.cols, 24 * 4); /* 21 m need 6 tiles of 4 m */
    CHECK_INT(sim.ground.rows, 16 * 4);
    sim_shutdown(&sim);
}

TEST_F(SmallSims, input_moves_nothing_without_a_hero) {
    Sim *sim = &fixture->sim;
    Vec3 start = { FLAT_X_M, FLAT_Y_M, 0 };
    int32_t body = world_add_entity(&sim->world, start, BODY_RADIUS_M, BODY_HEIGHT_M);
    Input east_jump = { .move = { 1, 0 } };
    east_jump.pressed[ACT_JUMP] = true;
    step_n(sim, &east_jump, SIM_HZ);
    const Vec3 end = sim->world.ents[body].pos;
    CHECK_NEAR(end.x, start.x, 0.0);
    CHECK_NEAR(end.y, start.y, 0.0);
    CHECK_NEAR(end.z, 0.0, JUMP_TOLERANCE_M);
    CHECK_INT(sim_step_count(sim), SIM_HZ);
}

TEST_F(SmallSims, set_hero_refuses_an_index_that_is_no_entity) {
    Sim *sim = &fixture->sim;
    sim_set_hero(sim, 0);
    CHECK_INT(sim->hero_entity, SIM_NO_HERO);
    int32_t hero = add_hero_on_flat_ground(sim);
    CHECK_INT(sim->hero_entity, hero);
    sim_set_hero(sim, hero + 1);
    CHECK_INT(sim->hero_entity, SIM_NO_HERO);
    sim_set_hero(sim, hero);
    CHECK_INT(sim->bodies.count, 1); /* her body, once */
    sim_set_hero(sim, -3);
    CHECK_INT(sim->hero_entity, SIM_NO_HERO);
    CHECK_INT(sim->bodies.count, 0);
}

/* Where the hero is, roughly, and the recorded hash of the bodies. Not of the whole
 * sim: that one changes with every system added, so each system records its own hash. */
TEST(scripted_run_ends_where_the_script_leads_with_the_golden_bodies) {
    Scene scene;
    REQUIRE(scene_init(&scene, &(SceneConfig){ NULL, TEST_CONFIG, VIEW_TOPDOWN, CELLS_PER_METRE }));
    Input in = { 0 };
    for (int32_t i = 0; i < SCRIPT_STEPS; i++) {
        scene_script(&scene, &in);
        scene_step(&scene, &in);
    }
    const Vec3 end = scene.sim.world.ents[scene.marker].pos;
    CHECK_NEAR(end.x, SCRIPT_END_X_M, 1);
    CHECK_NEAR(end.y, SCRIPT_END_Y_M, SCRIPT_TOLERANCE_M);
    CHECK_GOLDEN("bodies_after_600_scripted_steps", world_hash(&scene.sim.world));
    scene_shutdown(&scene);
}

TEST(sim_hash_repeats_for_the_same_seed_and_script) {
    CHECK_INT(sim_hash_after_script(NEVER), sim_hash_after_script(NEVER));
}

TEST(sim_hash_differs_after_one_step_of_different_input) {
    CHECK(sim_hash_after_script(NEVER) != sim_hash_after_script(70));
}

TEST(sim_hash_is_the_same_in_both_views_zoomed_and_drawn_or_not) {
    ViewOut out;
    if (CHECK(view_out_init(&out, VIEW_COLS, VIEW_ROWS))) {
        uint32_t topdown_undrawn = scene_sim_hash_after_script(VIEW_TOPDOWN, 0, NULL);
        CHECK_INT(scene_sim_hash_after_script(VIEW_SIDE, ZOOM_KEY_EVERY_STEPS, &out),
                  topdown_undrawn);
    }
    view_out_free(&out);
}

/* One change per entry of sim_hash, in the slots of sim.c. A new system adds its change under
 * its slot's comment: left out of the hash, it fails here. */
TEST_F(SmallSims, sim_hash_sees_a_change_in_every_part) {
    Sim *sim = &fixture->sim;
    int32_t hero = add_hero_on_flat_ground(sim);
    uint32_t hash = sim_hash(sim);
    sim->seed++;
    CHECK(hash_moved(sim, &hash));
    /*  0 terrain */
    sim->terrain.height[0] += 1.0f;
    terrain_update_height_bounds(&sim->terrain);
    CHECK(hash_moved(sim, &hash));
    sim->biomes.hash++;
    CHECK(hash_moved(sim, &hash));
    /*  1 clock and calendar */
    sim->clock.day_s += 1.0;
    CHECK(hash_moved(sim, &hash));
    /*  2 sky */
    /*  3 atmosphere, clouds */
    sim->atmosphere.humidity_at_mean += 0.01f;
    CHECK(hash_moved(sim, &hash));
    /*  4 wind field */
    sim->wind.drift_x_m += 1;
    CHECK(hash_moved(sim, &hash));
    /*  5 agents decide */
    sim->hero_entity = SIM_NO_HERO;
    CHECK(hash_moved(sim, &hash));
    sim->hero.heading_rad += 1;
    CHECK(hash_moved(sim, &hash));
    /*  6 bodies */
    sim->world.ents[hero].pos.x += 1.0f;
    CHECK(hash_moved(sim, &hash));
    Shape post = shape_post((Vec3){ 15, 15, 0 }, 0.1f, 1);
    colliders_add(&sim->colliders, &post, &SURFACE_WOOD);
    CHECK(hash_moved(sim, &hash));
    sim->bodies.pos_x[sim->hero_body] += 1.0f;
    CHECK(hash_moved(sim, &hash));
    sim->hero_body = BODY_NONE;
    CHECK(hash_moved(sim, &hash));
    sim->stones.thrown++;
    CHECK(hash_moved(sim, &hash));
    /*  7 hero body */
    sim->gait.phase += 0.1f;
    CHECK(hash_moved(sim, &hash));
    sim->sword.time_s += 0.1f;
    CHECK(hash_moved(sim, &hash));
    sim->outfit.cloth.pos[0].x += 1;
    CHECK(hash_moved(sim, &hash));
    /*  8 vegetation */
    sim->ground.calendar_day += 1.0;
    CHECK(hash_moved(sim, &hash));
    grass_pluck(&sim->grass, (Vec2){ 0.5f, 0 });
    CHECK(hash_moved(sim, &hash));
    /*  9 precipitation */
    sim->rain.landed++;
    CHECK(hash_moved(sim, &hash));
    /* 10 water */
    sim->koi.count++;
    CHECK(hash_moved(sim, &hash));
    /* 11 ground */
    /* 12 fire */
    /* 13 objects */
    /* 14 particles */
    sim->fireflies.rng.state++;
    CHECK(hash_moved(sim, &hash));
    /* 15 light sources */
}

/* a tenth of the way in 2 s: the wind follows the weather with a lag of 20 s */
TEST_F(SmallSims, wind_follows_the_weather) {
    Sim *sim = &fixture->sim;
    Input idle = { 0 };
    clock_set_time_scale(&sim->clock, 0);
    atmosphere_hold(&sim->atmosphere, REGIME_STORM);
    atmosphere_settle(&sim->atmosphere, clock_calendar_day(&sim->clock));
    const Vec2 storm_mps = sim_atmosphere(sim)->wind_mean_mps;
    const float before_mps = vec2_len(vec2_sub(sim->wind.mean_mps, storm_mps));
    REQUIRE(before_mps > 5);
    step_n(sim, &idle, 2 * SIM_HZ);
    const float after_mps = vec2_len(vec2_sub(sim->wind.mean_mps, storm_mps));
    CHECK_REL(after_mps / before_mps, exp(-0.1), 0.02);
}

/* from the first moment, and after the clock is set, but not a wind that is held */
TEST_F(SmallSims, new_sim_and_a_set_clock_have_the_wind_of_their_hour) {
    Sim *sim = &fixture->sim;
    const Atmosphere *air = sim_atmosphere(sim);
    CHECK(vec2_len(air->wind_mean_mps) > 1);
    CHECK_NEAR(vec2_len(vec2_sub(sim->wind.mean_mps, air->wind_mean_mps)), 0.0, 0.0);
    sim_set_calendar(sim, 20, CLOCK_NOON_S);
    CHECK_NEAR(vec2_len(vec2_sub(sim->wind.mean_mps, air->wind_mean_mps)), 0.0, 0.0);
    wind_set_mean(&sim->wind, (Vec2){ 5, 0 });
    sim_set_calendar(sim, 40, CLOCK_NOON_S);
    CHECK_NEAR(sim->wind.mean_mps.x, 5.0, 0.0);
}

TEST_F(SmallSims, light_of_a_step_is_that_under_the_clouds_of_the_same_step) {
    Sim *sim = &fixture->sim;
    sim_hold_weather(sim, REGIME_CLEAR);
    atmosphere_hold(&sim->atmosphere, REGIME_OVERCAST);
    step_n(sim, &(Input){ 0 }, SIM_HZ);
    CHECK(sim_atmosphere(sim)->cloud_cover > 0.05f);
    CHECK_NEAR(sim_sky(sim)->cloud_cover, sim_atmosphere(sim)->cloud_cover, 0.0);
}

/* a covered sky dims her light in the step in which it covers, and an open one is what it was */
TEST_F(SmallSims, light_is_that_under_the_clouds) {
    Sim *sim = &fixture->sim;
    sim_hold_weather(sim, REGIME_CLEAR);
    const float clear_lux = sky_light_ground_lux(sim_sky(sim));
    const SkyLight clear = sky_light_at(sim_clock(sim));
    CHECK_NEAR(clear_lux, sky_light_ground_lux(&clear), 0.0);
    sim_hold_weather(sim, REGIME_RAIN);
    CHECK_REL(sky_light_ground_lux(sim_sky(sim)) / clear_lux, 0.25, 0.01);
    CHECK_NEAR(sim_sky(sim)->sun_lux, 0.0, 1e-3);
    CHECK(vec2_len(vec2_sub(sim->wind.mean_mps, sim_atmosphere(sim)->wind_mean_mps)) < 1e-6f);
}

/* also the test of the wind's place in the step: she moves after it, so it is a step behind her */
TEST_F(SmallSims, wind_field_follows_the_hero) {
    Sim *sim = &fixture->sim;
    const Entity *hero = &sim->world.ents[add_hero_on_flat_ground(sim)];
    Input east = { .move = { 1, 0 } };
    step_n(sim, &east, SIM_HZ);
    CHECK_NEAR(sim->wind.centre_m.x, hero->prev.x, 0.0);
    CHECK(hero->pos.x > hero->prev.x + 0.01f);
    CHECK_NEAR(sim->wind.centre_m.y, hero->pos.y, 0.0);
}

/* sim_hash holds the raw seed, so it cannot show that a system uses its seed; the system's own
 * hash can. Same slots: a seeded system's hash differs, an unseeded one's is equal. */
TEST_F(SmallSims, each_seeded_system_hashes_apart_for_two_seeds) {
    const Sim *sim = &fixture->sim, *other = &fixture->other_seed;
    /*  0 terrain */
    CHECK_INT(terrain_hash(&other->terrain), terrain_hash(&sim->terrain));
    /*  1 clock and calendar */
    CHECK_INT(clock_hash(&other->clock), clock_hash(&sim->clock));
    /*  2 sky */
    CHECK(other->stars.x[0] != sim->stars.x[0]);
    /*  3 atmosphere, clouds */
    CHECK(atmosphere_hash(&other->atmosphere) != atmosphere_hash(&sim->atmosphere));
    /*  4 wind field */
    CHECK(wind_hash(&other->wind) != wind_hash(&sim->wind));
    /*  5 agents decide */
    /*  6 bodies */
    CHECK(world_hash(&other->world) != world_hash(&sim->world));
    CHECK_INT(colliders_hash(&other->colliders), colliders_hash(&sim->colliders));
    CHECK_INT(bodies_hash(&other->bodies), bodies_hash(&sim->bodies));
    CHECK_INT(stones_hash(&other->stones), stones_hash(&sim->stones));
    /*  7 hero body */
    /*  8 vegetation */
    CHECK_INT(ground_hash(&other->ground), ground_hash(&sim->ground));
    CHECK_INT(grass_hash(&other->grass), grass_hash(&sim->grass)); /* bare */
    grass_sow(&fixture->sim.grass, sim_land(sim));
    grass_sow(&fixture->other_seed.grass, sim_land(other));
    CHECK(grass_hash(&other->grass) != grass_hash(&sim->grass));
    /*  9 precipitation */
    CHECK(rain_hash(&other->rain) != rain_hash(&sim->rain));
    /* 10 water */
    CHECK(koi_hash(&other->koi) != koi_hash(&sim->koi));
    /* 11 ground */
    /* 12 fire */
    /* 13 objects */
    /* 14 particles */
    CHECK(fireflies_hash(&other->fireflies) != fireflies_hash(&sim->fireflies));
    /* 15 light sources */
}

/* day 172 at noon: 105.8 klux of sun on level ground; the light must follow at once */
TEST_F(SmallSims, setting_the_calendar_sets_the_light_and_a_step_keeps_it_current) {
    Sim *sim = &fixture->sim;
    sim_hold_weather(sim, REGIME_CLEAR);
    CHECK(sim_sky(sim)->sun_lux > 10000.0f); /* a new sim begins at 06:00, before any step */
    sim_set_calendar(sim, 172, 12 * CLOCK_HOUR_S);
    CHECK_REL(sim_sky(sim)->sun_lux * sim_sky(sim)->sun_dir.z, 105800.0f, 0.01f);
    sim_set_calendar(sim, 172, 18 * CLOCK_HOUR_S);
    const float at_six = sim_sky(sim)->sun_lux;
    CHECK(at_six < 60000.0f);
    const Input idle = input_neutral();
    sim_step(sim, &idle);
    CHECK(sim_sky(sim)->sun_lux < at_six);
}

/* prints the terrain's refusal on stderr: that line in the test output is expected */
TEST(failed_init_leaves_a_zeroed_sim) {
    Sim sim;
    CHECK(!sim_init_with_terrain(&sim, &TEST_CONFIG, SMALL_POSTS_X, 1));
    CHECK_INT(sim_seed(&sim), 0);
    CHECK(sim.terrain.height == NULL);
    CHECK(sim.ground.tile_current_day == NULL);
    CHECK(sim.grass.cover == NULL);
    CHECK_INT(sim.clock.day_of_year, 0);
    sim_shutdown(&sim);
}

/* A beach that falls 0.25 m per metre to the east, the sea level at its x = 8 line. She stands 1.1
 * m deep at x = 12.4 and walks on along the shore when she also holds north. */
TEST_F(SmallSims, hero_wades_chest_deep_and_no_further) {
    Sim *sim = &fixture->sim;
    for (int32_t i = 0; i < SMALL_POSTS_X * SMALL_POSTS_Y; i++) {
        sim->terrain.height[i] = 2 - 0.25f * (float)(i % SMALL_POSTS_X);
    }
    terrain_update_height_bounds(&sim->terrain);
    sim->terrain.sea_level_m = 0;
    int32_t hero = add_hero_on_flat_ground(sim);
    Input east = { .move = { 1, 0 } }, north_east = { .move = { 1, 1 } };
    sim_set_hero_pace(sim, BRISK_PACE);
    step_n(sim, &east, 180);
    CHECK_NEAR(sim->world.ents[hero].pos.x, 12.4, 0.01);
    CHECK_NEAR(sim->world.ents[hero].pos.y, FLAT_Y_M, 0.0);
    step_n(sim, &north_east, 120);
    CHECK_NEAR(sim->world.ents[hero].pos.x, 12.4, 0.01);
    CHECK(sim->world.ents[hero].pos.y > FLAT_Y_M + 1);
}

/* The bed falls to the south by 0.2 and to the west by 0.1 m per metre, sea level at (10, 8).
 * Holding south alone she comes to 1.1 m of water at y = 2.5, then slides along it. Downhill at 0.2
 * she wants 0.705 of her 3 m/s; the part of that along the shore is left, 0.845 m/s east and 0.423
 * south. */
TEST_F(SmallSims, hero_slides_along_deep_water_with_one_key_held) {
    Sim *sim = &fixture->sim;
    for (int32_t i = 0; i < SMALL_POSTS_X * SMALL_POSTS_Y; i++) {
        float x_m = (float)(i % SMALL_POSTS_X), y_m = (float)(i / SMALL_POSTS_X);
        sim->terrain.height[i] = 0.2f * (y_m - 8) + 0.1f * (x_m - FLAT_X_M);
    }
    terrain_update_height_bounds(&sim->terrain);
    sim->terrain.sea_level_m = 0;
    int32_t hero = add_hero_on_flat_ground(sim);
    Input south = { .move = { 0, -1 } };
    sim_set_hero_pace(sim, BRISK_PACE);
    const Entity *her = &sim->world.ents[hero];
    int32_t steps = 0;
    while (steps++ < 600 && her->pos.x < FLAT_X_M + 0.5f) {
        step_n(sim, &south, 1);
        CHECK(her->pos.x < FLAT_X_M + 0.01f || her->pos.y < 2.51f); /* straight there */
    }
    const Vec3 slides_from = her->pos;
    CHECK_NEAR(slides_from.y, 2.5 - 0.25, 0.03);
    step_n(sim, &south, SIM_HZ);
    CHECK_NEAR(her->pos.x - slides_from.x, 0.845, 0.02);
    CHECK_NEAR(her->pos.y - slides_from.y, -0.423, 0.02);
}

/* The same beach, 1.1 m deep at x = 12.4. She holds north-east against the deep water and meets a
 * post out in it that turns her to the land (0.35 m out, so she touches it at 39 degrees and the
 * way round is open), then a wall from the land into the deep: she passes the one and stops at the
 * other. Never too deep, never in either, never faster than she walks. */
TEST_F(SmallSims, hero_slides_along_deep_water_and_what_stands_at_it) {
    Sim *sim = &fixture->sim;
    const Entity *hero = add_hero_at_the_deep_water(sim);
    const Shape post = shape_post((Vec3){ 12.75f, 6, -5 }, 0.15f, 10);
    const Shape wall = shape_wall((Vec3){ 14, 12, -5 }, (Vec2){ 3, 0.2f }, 10);
    colliders_add(&sim->colliders, &post, &SURFACE_WOOD);
    colliders_add(&sim->colliders, &wall, &SURFACE_WOOD);
    float deepest_x = 0, nearest_m = 1, fastest_m = 0;
    for (int32_t i = 0; i < 12 * SIM_HZ; i++) {
        sim_step(sim, &(Input){ .move = { 1, 1 } });
        const Vec2 at = { hero->pos.x, hero->pos.y };
        deepest_x = fmaxf(deepest_x, at.x);
        nearest_m = fminf(nearest_m, shape_footprint_gap(&post, at).gap_m - BODY_RADIUS_M);
        nearest_m = fminf(nearest_m, shape_footprint_gap(&wall, at).gap_m - BODY_RADIUS_M);
        fastest_m = fmaxf(fastest_m, hypotf(at.x - hero->prev.x, at.y - hero->prev.y));
        /* along the shore: what she keeps is the speed north, 0.764 of 3 m/s down that slope */
        if (i == 3 * SIM_HZ / 2) {
            CHECK_NEAR(hero->vel.x, 0, 0.05);
            CHECK_NEAR(hero->vel.y, 0.764f * 3 / sqrtf(2), 0.05);
        }
    }
    CHECK_NEAR(deepest_x, 12.4, 0.01);
    CHECK_NEAR(nearest_m, 0, 1e-3);
    CHECK(fastest_m <= 3 * SIM_DT_S * 1.002f);
    CHECK_NEAR(hero->pos.y, 11.8f - BODY_RADIUS_M, 0.02);
}

/* The post 0.05 m out is met at 84 degrees: sliding would lead out into the deep. She stands still
 * between the two, and goes on when she turns to the land. */
TEST_F(SmallSims, hero_stands_still_where_a_post_and_deep_water_close_the_way) {
    Sim *sim = &fixture->sim;
    const Entity *hero = add_hero_at_the_deep_water(sim);
    const Shape post = shape_post((Vec3){ 12.45f, 6, -5 }, 0.15f, 10);
    colliders_add(&sim->colliders, &post, &SURFACE_WOOD);
    step_n(sim, &(Input){ .move = { 1, 1 } }, 5 * SIM_HZ);
    const Vec3 stands = hero->pos;
    CHECK_NEAR(stands.y, 6 - sqrtf(0.45f * 0.45f - 0.05f * 0.05f), 0.01);
    step_n(sim, &(Input){ .move = { 1, 1 } }, SIM_HZ);
    CHECK_NEAR(hero->pos.x, stands.x, 1e-3);
    CHECK_NEAR(hero->pos.y, stands.y, 1e-3);
    step_n(sim, &(Input){ .move = { -1, 0 } }, SIM_HZ);
    step_n(sim, &(Input){ .move = { 0, 1 } }, 2 * SIM_HZ);
    CHECK(hero->pos.y > 7);
}

/* Set down where the water is 2 m too deep, the nearest place to stand is 8 m up the bed: she is
 * not thrown there but goes there, as fast as she walks and whichever way she wants to. */
TEST_F(SmallSims, a_hero_set_down_in_the_deep_is_not_thrown_ashore) {
    Sim *sim = &fixture->sim;
    for (int32_t i = 0; i < SMALL_POSTS_X * SMALL_POSTS_Y; i++) {
        sim->terrain.height[i] = -3.1f - 0.25f * ((float)(i % SMALL_POSTS_X) - FLAT_X_M);
    }
    terrain_update_height_bounds(&sim->terrain);
    sim->terrain.sea_level_m = 0;
    const Entity *hero = &sim->world.ents[add_hero_on_flat_ground(sim)];
    float farthest_m = 0;
    for (int32_t i = 0; i < 10 * SIM_HZ; i++) {
        sim_step(sim, &(Input){ .move = { 1, 0 } });
        farthest_m = fmaxf(farthest_m, fabsf(hero->pos.x - hero->prev.x));
    }
    CHECK(hero->pos.x < FLAT_X_M - 0.1f);
    CHECK(farthest_m < HERO_WALK_MPS * SIM_DT_S);
    CHECK_NEAR(hero->pos.y, FLAT_Y_M, 0);
}

TEST_F(SmallSims, shutdown_leaves_nothing_and_twice_is_harmless) {
    Sim *sim = &fixture->sim;
    Input idle = { 0 };
    add_hero_on_flat_ground(sim);
    sim_step(sim, &idle);
    sim_shutdown(sim);
    CHECK_INT(sim->world.nents, 0);
    CHECK_INT(sim_step_count(sim), 0);
    CHECK(sim->terrain.height == NULL);
    CHECK(sim->ground.tile_current_day == NULL);
    sim_shutdown(sim);
}

/* rolling alone slows it by 5/7 c g: 3.57 m from 2 m/s with the 0.08 of short grass, 2.00 m with
 * the 0.143 of grass of 90 cm */
TEST_F(SmallSims, stone_rolls_half_as_far_in_tall_grass) {
    Sim *sims[] = { &fixture->sim, &fixture->other_seed };
    double rolled_m[2];
    plant_evenly(&sims[1]->grass, 90, 90);
    for (int32_t i = 0; i < 2; i++) {
        const float r = STONE_RADIUS_M;
        const BodySpawn stone = { .pos = { FLAT_X_M, FLAT_Y_M, r },
                                  .vel_mps = { 2, 0, 0 },
                                  .spin_rad_s = { 0, 2 / r, 0 },
                                  .radius_m = r,
                                  .mass_kg = 1.4f,
                                  .friction = 1 };
        const BodyId id = bodies_add(&sims[i]->bodies, &stone);
        step_n(sims[i], &(Input){ 0 }, 5 * SIM_HZ);
        rolled_m[i] = (double)(bodies_pos_at(&sims[i]->bodies, id, 1).x - FLAT_X_M);
    }
    CHECK_NEAR(rolled_m[0], 3.57, 0.05);
    CHECK_NEAR(rolled_m[1], 2.00, 0.03);
}

/* She walks east. Her prints lie 0.7 m apart, and what her legs fold on their way joins them. The
 * grass meets two legs and her hips, not the capsule that stones bounce off. */
TEST_F(SmallSims, her_track_through_the_grass_has_no_gaps) {
    Sim *sim = &fixture->sim;
    const Grass *grass = &sim->grass;
    plant_evenly(&sim->grass, 60, 60);
    sim->grass.is_sown = true;
    add_hero_on_flat_ground(sim);
    step_n(sim, &(Input){ .move = { 1, 0 } }, 4 * SIM_HZ);
    double weakest = 1, strongest = 0;
    const GroundCell from = ground_cell_of((Vec2){ FLAT_X_M + 1, FLAT_Y_M });
    for (int32_t col = 0; col < 12; col++) {
        uint8_t level = 0;
        for (int32_t row = -2; row <= 2; row++) {
            const uint8_t here =
                grass->lying[ground_index(grass->grid, from.ix + col, from.iy + row)];
            level = here > level ? here : level;
        }
        weakest = fmin(weakest, (double)grass_lying_share(level));
        strongest = fmax(strongest, (double)grass_lying_share(level));
    }
    CHECK(weakest > 0.3);
    const double under_a_sole = 1 - exp(-26.7 / 30); /* 1.09 body weights on it */
    CHECK(strongest > 0.8 * under_a_sole && strongest < 1.01 * under_a_sole);
    CHECK_INT(grass->obstacle_count, 3);
    for (int32_t i = 0; i < grass->obstacle_count; i++) {
        CHECK(grass->obstacles[i].radius_m < BODY_RADIUS_M);
    }
}

/* In 35 cm of grass and no wind, on lines a few cm apart over the cells of 25 cm: some tuft in
 * every cell of her way leans well over, and comes back past upright when she is gone. */
TEST_F(SmallSims, her_legs_sway_the_grass_on_every_line_that_she_walks) {
    const Grass *grass = &fixture->sim.grass;
    for (int32_t line = 0; line < 5; line++) {
        walker_in_calm_grass(&fixture->sim, (Vec2){ FLAT_X_M, FLAT_Y_M + 0.05f * (float)line }, 35);
        const GroundCell from = ground_cell_of((Vec2){ FLAT_X_M + 1, FLAT_Y_M - 0.5f });
        Vec2 furthest[COLS_OF_WAY][ROWS_OF_WAY] = { 0 };
        float back[COLS_OF_WAY] = { 0 };
        for (int32_t i = 0; i < 6 * SIM_HZ; i++) {
            sim_step(&fixture->sim, &(Input){ .move = { 1, 0 } });
            for (int32_t n = 0; n < COLS_OF_WAY * ROWS_OF_WAY; n++) {
                const int32_t col = n / ROWS_OF_WAY, row = n % ROWS_OF_WAY;
                Vec2 *most = &furthest[col][row];
                const GroundCell cell = { from.ix + col, from.iy + row };
                const Vec2 lean = grass_sway_at(grass, cell).lean_rad;
                *most = vec2_len(lean) > vec2_len(*most) ? lean : *most;
                back[col] = fminf(back[col], vec2_dot(lean, vec2_norm(*most)));
            }
        }
        double least = 10, least_back = 10;
        for (int32_t col = 0; col < COLS_OF_WAY; col++) {
            double most = 0;
            for (int32_t row = 0; row < ROWS_OF_WAY; row++) {
                most = fmax(most, (double)vec2_len(furthest[col][row]));
            }
            least = fmin(least, most);
            least_back = fmin(least_back, (double)-back[col]);
        }
        printf("    %2d cm aside: every cell leans over %.2f rad and back %.3f\n", line * 5, least,
               least_back);
        CHECK(least > 0.26); /* 15 degrees */
        CHECK(least_back > 0.02);
    }
}

/* the posts that the grass meets go where her body goes, each at its own speed */
TEST_F(SmallSims, grass_meets_her_legs_as_they_swing) {
    Sim *sim = &fixture->sim;
    walker_in_calm_grass(sim, (Vec2){ FLAT_X_M, FLAT_Y_M }, 60);
    step_n(sim, &(Input){ .move = { 1, 0 } }, SIM_HZ);
    float fastest = 0, slowest = 10;
    for (int32_t i = 0; i < SIM_HZ; i++) {
        sim_step(sim, &(Input){ .move = { 1, 0 } });
        const GrassObstacle *parts = sim->grass.obstacles;
        for (int32_t side = 0; side < SIDE_COUNT; side++) {
            const Vec3 ankle = sim->gait.body.joint[joint_of(JOINT_ANKLE, side)];
            CHECK(fabsf(parts[side].at_m.x - ankle.x) < 0.25f);
            CHECK(parts[side].centre_up_m - parts[side].radius_m < ankle.z); /* down to the sole */
            CHECK(parts[side].radius_m > 0.04f && parts[side].radius_m < 0.08f); /* a calf */
            fastest = fmaxf(fastest, parts[side].vel_mps.x);
            slowest = fminf(slowest, parts[side].vel_mps.x);
        }
        CHECK_NEAR(parts[SIDE_COUNT].vel_mps.x, HERO_WALK_MPS, 0.4);
    }
    CHECK(fastest > 2 * HERO_WALK_MPS); /* the leg that swings goes past the one that stands */
    CHECK(slowest < 0.7f * HERO_WALK_MPS);
}

TEST_F(SmallSims, feet_in_the_air_or_on_a_block_leave_the_grass_alone) {
    Sim *sim = &fixture->sim, *on_block = &fixture->other_seed;
    walker_in_calm_grass(sim, (Vec2){ FLAT_X_M, FLAT_Y_M }, 60);
    sim->world.ents[sim->hero_entity].pos.z = 2;
    step_n(sim, &(Input){ 0 }, 30); /* she has fallen 1.2 of the 2 m */
    CHECK_NEAR(most_lying(&sim->grass), 0, 0);
    step_n(sim, &(Input){ 0 }, SIM_HZ);
    CHECK(most_lying(&sim->grass) > 0.3);

    const Shape block = shape_wall((Vec3){ FLAT_X_M, FLAT_Y_M, 0 }, (Vec2){ 1, 1 }, 0.2f);
    colliders_add(&on_block->colliders, &block, &SURFACE_WOOD);
    walker_in_calm_grass(on_block, (Vec2){ FLAT_X_M, FLAT_Y_M }, 60);
    on_block->world.ents[on_block->hero_entity].pos.z = 0.2f;
    step_n(on_block, &(Input){ 0 }, SIM_HZ);
    CHECK_NEAR(on_block->world.ents[on_block->hero_entity].pos.z, 0.2, 0.01);
    CHECK_NEAR(most_lying(&on_block->grass), 0, 0);
}

TEST_F(SmallSims, faster_runner_presses_harder) {
    Sim *sims[] = { &fixture->sim, &fixture->other_seed };
    const float speeds_mps[] = { 2.5f, 7 };
    const float over_middles_m = FLAT_Y_M + GROUND_CELL_M / 2; /* of the tufts */
    double lying[2];
    for (int32_t i = 0; i < 2; i++) {
        walker_in_calm_grass(sims[i], (Vec2){ FLAT_X_M, over_middles_m }, 60);
        sim_set_hero_pace(sims[i], (HeroPace){ HERO_WALK_MPS, speeds_mps[i], 0 });
        step_n(sims[i], &(Input){ .move = { 1, 0 }, .held[ACT_RUN] = true }, 3 * SIM_HZ);
        /* the hardest trodden tuft: it takes some steps until a sole meets one in the middle */
        lying[i] = most_lying(&sims[i]->grass);
    }
    /* at 2.2 and 6.1 m/s, as the grass slows her: 2.14 and 2.93 body weights on a sole */
    CHECK_NEAR(lying[0], 1 - exp(-2.14 * 24.5 / 30), 0.04);
    CHECK_NEAR(lying[1], 1 - exp(-2.93 * 24.5 / 30), 0.04);
}

/* the way before her counts, not the shoots that lie under her already */
TEST_F(SmallSims, tall_grass_slows_her_and_a_trail_less) {
    Sim *sim = &fixture->sim;
    const Input east = { .move = { 1, 0 } };
    const Entity *hero = &sim->world.ents[0];
    walker_in_calm_grass(sim, (Vec2){ FLAT_X_M, FLAT_Y_M }, 60);
    REQUIRE(sim->hero_entity == 0);
    step_n(sim, &east, 3 * SIM_HZ);
    CHECK_NEAR(hero->vel.x, HERO_WALK_MPS / sqrtf(1.3f), 0.01);

    const size_t cells = (size_t)sim->ground.cols * (size_t)sim->ground.rows;
    memset(sim->grass.lying, grass_lying_level(0.5f), cells);
    step_n(sim, &east, 2 * SIM_HZ);
    CHECK_NEAR(hero->vel.x, HERO_WALK_MPS / sqrtf(1.15f), 0.01);

    memset(sim->grass.cover, 0, cells);
    step_n(sim, &east, 2 * SIM_HZ);
    CHECK_NEAR(hero->vel.x, HERO_WALK_MPS, 0.01);
}

/* over a block she goes as on a road, whatever grows round it */
TEST_F(SmallSims, grass_under_a_block_does_not_slow_her) {
    Sim *sim = &fixture->sim;
    const Shape block = shape_wall((Vec3){ FLAT_X_M + 3, FLAT_Y_M, 0 }, (Vec2){ 5, 1 }, 0.2f);
    colliders_add(&sim->colliders, &block, &SURFACE_WOOD);
    walker_in_calm_grass(sim, (Vec2){ FLAT_X_M, FLAT_Y_M }, 60);
    sim->world.ents[sim->hero_entity].pos.z = 0.2f;
    step_n(sim, &(Input){ .move = { 1, 0 } }, 3 * SIM_HZ);
    CHECK_NEAR(sim->world.ents[sim->hero_entity].pos.z, 0.2, 0.01);
    CHECK_NEAR(sim->world.ents[sim->hero_entity].vel.x, HERO_WALK_MPS, 0.01);
}

/* a runner's foot presses harder than a walker's; after 6 hours 1 / e of the trail is left */
TEST_F(SmallSims, her_steps_leave_a_trail_that_rises_again) {
    Sim *sims[] = { &fixture->sim, &fixture->other_seed };
    double lying[2];
    for (int32_t i = 0; i < 2; i++) {
        Input east = { .move = { 1, 0 } };
        east.held[ACT_RUN] = i == 1;
        plant_evenly(&sims[i]->grass, 60, 60);
        sims[i]->grass.is_sown = true;
        add_hero_on_flat_ground(sims[i]);
        step_n(sims[i], &east, SIM_HZ);
        lying[i] = most_lying(&sims[i]->grass);
    }
    CHECK(lying[0] > 0.3 && lying[1] > 1.3 * lying[0]);
    sim_set_hero(&fixture->sim, SIM_NO_HERO);
    clock_set_time_scale(&fixture->sim.clock, 3600);
    step_n(&fixture->sim, &(Input){ 0 }, 6 * 60);
    CHECK_NEAR(most_lying(&fixture->sim.grass) / lying[0], exp(-1), 0.01);
}

static bool small_sims_setup(SmallSims *fixture) {
    const SimConfig other_config = { .seed = OTHER_SEED };
    return sim_init_with_terrain(&fixture->sim, &TEST_CONFIG, SMALL_POSTS_X, SMALL_POSTS_Y) &&
           sim_init_with_terrain(&fixture->other_seed, &other_config, SMALL_POSTS_X, SMALL_POSTS_Y);
}

/* grass that nothing has touched yet, and the hero in it */
static void walker_in_calm_grass(Sim *sim, Vec2 at, uint8_t length_cm) {
    plant_evenly(&sim->grass, length_cm, length_cm);
    sim->grass.is_sown = true;
    grass_pluck(&sim->grass, (Vec2){ 0, 0 });
    wind_set_mean(&sim->wind, (Vec2){ 0, 0 });
    if (sim->hero_entity == SIM_NO_HERO) {
        add_hero_on_flat_ground(sim);
    }
    sim->world.ents[sim->hero_entity].pos = (Vec3){ at.x, at.y, 0 };
}

/* the largest share of a tuft that lies */
static double most_lying(const Grass *grass) {
    uint8_t level = 0;
    for (int32_t i = 0; i < grass->grid->cols * grass->grid->rows; i++) {
        level = grass->lying[i] > level ? grass->lying[i] : level;
    }
    return (double)grass_lying_share(level);
}

static void small_sims_teardown(SmallSims *fixture) {
    sim_shutdown(&fixture->sim);
    sim_shutdown(&fixture->other_seed);
}

/* the bed falls 0.25 m per metre to the east from the sea's edge at x = 8; she is at (12, 2) */
static const Entity *add_hero_at_the_deep_water(Sim *sim) {
    for (int32_t i = 0; i < SMALL_POSTS_X * SMALL_POSTS_Y; i++) {
        sim->terrain.height[i] = 2 - 0.25f * (float)(i % SMALL_POSTS_X);
    }
    terrain_update_height_bounds(&sim->terrain);
    sim->terrain.sea_level_m = 0;
    const Entity *hero = &sim->world.ents[add_hero_on_flat_ground(sim)];
    sim_place_hero(sim, (Vec2){ 12, 2 });
    sim_set_hero_pace(sim, BRISK_PACE);
    return hero;
}

static bool hash_moved(const Sim *sim, uint32_t *last_hash) {
    uint32_t hash = sim_hash(sim);
    bool moved = hash != *last_hash;
    *last_hash = hash;
    return moved;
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

/* run_at_step: the one step on which the hero runs whatever the script says, or NEVER */
static uint32_t sim_hash_after_script(int32_t run_at_step) {
    Sim sim;
    if (!CHECK(sim_init(&sim, &TEST_CONFIG))) {
        return 0;
    }
    add_hero_on_flat_ground(&sim);
    Input in = { 0 };
    for (int32_t i = 0; i < SCRIPT_STEPS; i++) {
        scene_at(0)->script(&in, sim_step_count(&sim));
        in.held[ACT_RUN] = in.held[ACT_RUN] || i == run_at_step;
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
    if (!CHECK(scene_init(&scene, &(SceneConfig){ NULL, TEST_CONFIG, view, CELLS_PER_METRE }))) {
        return 0;
    }
    Input in = { 0 };
    for (int32_t i = 0; i < SCRIPT_STEPS; i++) {
        scene_script(&scene, &in);
        in.pressed[ACT_ZOOM] = zoom_key_every_steps && i % zoom_key_every_steps == 0;
        scene_step(&scene, &in);
        if (draw_into) {
            scene_draw(&scene, DRAW_ALPHA, draw_into);
        }
    }
    uint32_t hash = sim_hash(&scene.sim);
    scene_shutdown(&scene);
    return hash;
}
