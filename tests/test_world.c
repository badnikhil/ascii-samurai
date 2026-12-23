#include "selftest.h"

#include <math.h>

#include "check.h"
#include "scene.h"
#include "world.h"

#define EPS 1e-3f
#define JUMP_APEX_TOLERANCE_M 0.1f
#define WALK_TOLERANCE_M 0.01f

static int32_t test_gravity_lands_on_terrain(void);
static int32_t test_walk_covers_speed_times_time(void);
static int32_t test_diagonal_walk_is_normalised(void);
static int32_t test_jump_apex(void);
static int32_t test_hill_and_checker(void);
static int32_t test_terrain_bounds_hold_every_post(void);

int32_t test_world_run(void) {
    return test_gravity_lands_on_terrain() + test_walk_covers_speed_times_time() +
           test_diagonal_walk_is_normalised() + test_jump_apex() + test_hill_and_checker() +
           test_terrain_bounds_hold_every_post();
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
    CHECK(terrain_checker_light(-0.5f, 0.5f) && !terrain_checker_light(-0.5f, -0.5f),
          "checker keeps alternating below zero");
    return failures;
}

static int32_t test_terrain_bounds_hold_every_post(void) {
    int32_t failures = 0;
    World w;
    world_init(&w, 1);
    bool bounded = true, top_reached = false, bottom_reached = false;
    for (int32_t i = 0; i < TERRAIN_W * TERRAIN_H; i++) {
        float h = w.terrain.height[i];
        bounded = bounded && h >= w.terrain.min_height_m && h <= w.terrain.max_height_m;
        top_reached = top_reached || h == w.terrain.max_height_m;
        bottom_reached = bottom_reached || h == w.terrain.min_height_m;
    }
    CHECK(bounded, "no post is outside the terrain's height bounds");
    CHECK(top_reached && bottom_reached, "the bounds are tight: some post reaches each");
    return failures;
}
