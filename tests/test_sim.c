#include <math.h>
#include <stddef.h>
#include <stdio.h>

#include "check.h"

#include "grass_fixture.h"
#include "grass_sow.h"
#include "physics_constants.h"
#include "scene.h"
#include "sim.h"
#include "sim_fixture.h"

#define SCRIPT_STEPS 600
#define NEVER (-1)
#define GAME_MINUTE_S 60.0
#define TILE_MIDDLE_X_M 10.0f /* where the awake ground moves on by a tile */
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

static bool hash_moved(const Sim *sim, uint32_t *last_hash);
static uint32_t sim_hash_after_script(int32_t run_at_step);
static uint32_t scene_sim_hash_after_script(ViewKind view, int32_t zoom_key_every_steps,
                                            ViewOut *draw_into);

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
    sim_set_hero_pace(sim, (HeroPace){ 1, 3, 0, 0 });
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

static bool hash_moved(const Sim *sim, uint32_t *last_hash) {
    uint32_t hash = sim_hash(sim);
    bool moved = hash != *last_hash;
    *last_hash = hash;
    return moved;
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
