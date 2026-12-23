#include "selftest.h"

#include <math.h>

#include "check.h"
#include "scene.h"
#include "world.h"

#define EPS 1e-3f
#define JUMP_APEX_TOLERANCE_M 0.1f
#define WALK_TOLERANCE_M 0.01f
#define SAMPLE_TOLERANCE_M 1e-5
#define SLOPE_PROBE_M 0.01f
#define SLOPE_TOLERANCE 1e-3f
#define CLEARLY_AIRBORNE_M 0.15f
#define LAUNCH_MPS 60.0f /* off the hill top faster than the ground can be followed */

static int32_t test_gravity_lands_on_terrain(void);
static int32_t test_walk_covers_speed_times_time(void);
static int32_t test_diagonal_walk_is_normalised(void);
static int32_t test_jump_apex(void);
static int32_t test_hill_and_checker(void);
static int32_t test_second_jump_waits_for_the_landing(void);
static int32_t test_entity_above_the_ground_is_not_grounded(void);
static int32_t test_terrain_sample_matches_height_and_slope(void);
static int32_t test_terrain_is_level_past_the_border(void);
static int32_t test_highest_within_bounds_the_ground_in_reach(void);

int32_t test_world_run(void) {
    return test_gravity_lands_on_terrain() + test_walk_covers_speed_times_time() +
           test_diagonal_walk_is_normalised() + test_jump_apex() + test_hill_and_checker() +
           test_second_jump_waits_for_the_landing() +
           test_entity_above_the_ground_is_not_grounded() +
           test_terrain_sample_matches_height_and_slope() +
           test_terrain_is_level_past_the_border() +
           test_highest_within_bounds_the_ground_in_reach();
}

static int32_t test_gravity_lands_on_terrain(void) {
    int32_t failures = 0;
    World w;
    world_init(&w, 1);
    int32_t e = world_add_entity(&w, (Vec3){ 10, 10, 5 }, 0.3f, 1.7f);
    CHECK(e == 0 && w.nents == 1, "entity added");
    for (int32_t i = 0; i < 2 * SIM_HZ; i++) { /* a 5 m drop lands in about 1 s */
        world_step(&w, SIM_DT_S);
    }
    float ground = terrain_height(&w.terrain, 10, 10);
    CHECK(w.ents[0].grounded && fabsf(w.ents[0].pos.z - ground) < EPS, "lands on the terrain");
    return failures;
}

static int32_t test_walk_covers_speed_times_time(void) {
    int32_t failures = 0;
    World w;
    world_init(&w, 1);
    world_add_entity(&w, (Vec3){ 10, 10, 0 }, 0.3f, 1.7f);
    entity_set_walk(&w.ents[0], (Vec2){ 1, 0 }, 3.0f);
    for (int32_t i = 0; i < SIM_HZ; i++) {
        world_step(&w, SIM_DT_S);
    }
    CHECK(fabsf(w.ents[0].pos.x - 13.0f) < WALK_TOLERANCE_M, "1 s at 3 m/s moves 3 m");
    return failures;
}

static int32_t test_diagonal_walk_is_normalised(void) {
    int32_t failures = 0;
    Entity e = { 0 };
    entity_set_walk(&e, (Vec2){ 1, 1 }, 6.0f);
    float speed = sqrtf(e.vel.x * e.vel.x + e.vel.y * e.vel.y);
    CHECK(fabsf(speed - 6.0f) < EPS, "diagonal input does not exceed the speed");
    return failures;
}

static int32_t test_jump_apex(void) {
    int32_t failures = 0;
    World w;
    world_init(&w, 1);
    world_add_entity(&w, (Vec3){ 10, 10, 0 }, 0.3f, 1.7f);
    world_step(&w, SIM_DT_S);
    entity_jump(&w.ents[0]);
    float top = 0;
    for (int32_t i = 0; i < SIM_HZ; i++) {
        world_step(&w, SIM_DT_S);
        top = fmaxf(top, w.ents[0].pos.z);
    }
    float expected = JUMP_MPS * JUMP_MPS / (2 * GRAVITY_MPS2); /* v^2 / 2g */
    CHECK(fabsf(top - expected) < JUMP_APEX_TOLERANCE_M, "jump apex is v^2/2g");
    return failures;
}

static int32_t test_hill_and_checker(void) {
    int32_t failures = 0;
    World w;
    world_init(&w, 1);
    CHECK(terrain_height(&w.terrain, 64, 64) > 2.0f && terrain_height(&w.terrain, 5, 5) < 0.01f,
          "one hill");
    CHECK(!terrain_checker_light(0.5f, 0.5f) && terrain_checker_light(1.5f, 0.5f),
          "checker alternates per m");
    return failures;
}

static int32_t test_second_jump_waits_for_the_landing(void) {
    int32_t failures = 0;
    World w;
    world_init(&w, 1);
    world_add_entity(&w, (Vec3){ 10, 10, 0 }, 0.3f, 1.7f);
    Entity *e = &w.ents[0];
    world_step(&w, SIM_DT_S);
    entity_jump(e);
    world_step(&w, SIM_DT_S);
    float rising_mps = e->vel.z;
    entity_jump(e);
    CHECK(!e->grounded && e->vel.z == rising_mps, "a jump asked for in the air is refused");
    for (int32_t i = 0; i < SIM_HZ; i++) {
        world_step(&w, SIM_DT_S);
    }
    entity_jump(e);
    CHECK(e->vel.z == JUMP_MPS, "after landing the jump is taken again");
    return failures;
}

static int32_t test_entity_above_the_ground_is_not_grounded(void) {
    int32_t failures = 0;
    World w;
    world_init(&w, 1);
    world_add_entity(&w, (Vec3){ 64, 64, 0 }, 0.3f, 1.7f);
    Entity *e = &w.ents[0];
    for (int32_t i = 0; i < SIM_HZ; i++) { /* land on the hill top */
        world_step(&w, SIM_DT_S);
    }
    CHECK(e->grounded, "standing on the hill top");
    entity_set_walk(e, (Vec2){ 1, 0 }, LAUNCH_MPS);
    float highest_m = 0;
    bool grounded_in_the_air = false;
    for (int32_t i = 0; i < SIM_HZ / 2; i++) {
        world_step(&w, SIM_DT_S);
        float above_m = e->pos.z - terrain_height(&w.terrain, e->pos.x, e->pos.y);
        highest_m = fmaxf(highest_m, above_m);
        grounded_in_the_air = grounded_in_the_air || (above_m > CLEARLY_AIRBORNE_M && e->grounded);
    }
    CHECK(highest_m > CLEARLY_AIRBORNE_M, "launched off the top it flies clear of the slope");
    CHECK(!grounded_in_the_air, "and is not grounded while it does");
    return failures;
}

static int32_t test_terrain_sample_matches_height_and_slope(void) {
    int32_t failures = 0;
    World w;
    world_init(&w, 1);
    const float x = 58.3f, y = 61.7f; /* on the flank of the hill, inside one cell */
    TerrainSample s = terrain_sample(&w.terrain, x, y);
    float east = terrain_height(&w.terrain, x + SLOPE_PROBE_M, y);
    float west = terrain_height(&w.terrain, x - SLOPE_PROBE_M, y);
    float north = terrain_height(&w.terrain, x, y + SLOPE_PROBE_M);
    float south = terrain_height(&w.terrain, x, y - SLOPE_PROBE_M);
    CHECK(fabs(s.height_m - (double)terrain_height(&w.terrain, x, y)) < SAMPLE_TOLERANCE_M,
          "the sample's height is terrain_height");
    CHECK(fabsf(s.slope_x - (east - west) / (2 * SLOPE_PROBE_M)) < SLOPE_TOLERANCE &&
              fabsf(s.slope_y - (north - south) / (2 * SLOPE_PROBE_M)) < SLOPE_TOLERANCE,
          "and its slopes are the height differences per metre");
    CHECK(s.slope_x > 0.05f && s.slope_y > 0.02f, "uphill towards the hill at (64, 64)");
    return failures;
}

static int32_t test_terrain_is_level_past_the_border(void) {
    int32_t failures = 0;
    World w;
    world_init(&w, 1);
    for (int32_t i = 0; i < TERRAIN_W * TERRAIN_H; i++) {
        w.terrain.height[i] = 0.5f * (float)(i % TERRAIN_W) + 0.25f * (float)(i / TERRAIN_W);
    }
    TerrainSample inside = terrain_sample(&w.terrain, 10, 10);
    TerrainSample west = terrain_sample(&w.terrain, -5, 10);
    TerrainSample north = terrain_sample(&w.terrain, 10, TERRAIN_H + 5);
    CHECK(inside.slope_x == 0.5f && inside.slope_y == 0.25f, "inside: the slopes of the plane");
    CHECK(west.slope_x == 0 && west.slope_y == 0.25f && west.height_m == 2.5,
          "west of the border the ground runs on level to the west");
    CHECK(north.slope_y == 0 && north.slope_x == 0.5f, "north of it, level to the north");
    return failures;
}

static int32_t test_highest_within_bounds_the_ground_in_reach(void) {
    int32_t failures = 0;
    World w;
    world_init(&w, 1);
    Rng rng;
    rng_seed(&rng, 5);
    bool bounded = true;
    for (int32_t i = 0; i < 2000; i++) { /* centres up to 10 m past the border too */
        float x = 148 * rng_unit(&rng) - 10, y = 148 * rng_unit(&rng) - 10;
        float reach_m = 3 * rng_unit(&rng);
        float highest = terrain_highest_within(&w.terrain, x, y, reach_m);
        float probe_x = x + reach_m * (2 * rng_unit(&rng) - 1);
        float probe_y = y + reach_m * (2 * rng_unit(&rng) - 1);
        bounded = bounded && terrain_height(&w.terrain, probe_x, probe_y) <= highest + EPS;
    }
    CHECK(bounded, "no ground within reach is higher than the bound");
    CHECK(terrain_highest_within(&w.terrain, 60, 64, 1) < w.terrain.height[64 + 64 * TERRAIN_W],
          "and a hill top out of reach does not count");
    return failures;
}
