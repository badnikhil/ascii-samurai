#include "selftest.h"

#include <math.h>
#include <stddef.h>
#include <string.h>

#include "check.h"
#include "clock.h"
#include "world.h"

#define EPS 1e-3f
#define JUMP_APEX_TOLERANCE_M 0.1f
#define WALK_TOLERANCE_M 0.01f
#define JUNK_BYTE 0xAB

static int32_t test_gravity_lands_on_terrain(void);
static int32_t test_walk_covers_speed_times_time(void);
static int32_t test_diagonal_walk_is_normalised(void);
static int32_t test_jump_apex(void);
static int32_t test_hill_and_checker(void);
static int32_t test_world_hash_is_equal_for_equal_worlds(void);
static int32_t test_world_hash_sees_each_kind_of_state(void);
static int32_t test_world_hash_ignores_padding_and_unused_slots(void);

int32_t test_world_run(void) {
    return test_gravity_lands_on_terrain() + test_walk_covers_speed_times_time() +
           test_diagonal_walk_is_normalised() + test_jump_apex() + test_hill_and_checker() +
           test_world_hash_is_equal_for_equal_worlds() + test_world_hash_sees_each_kind_of_state() +
           test_world_hash_ignores_padding_and_unused_slots();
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

static int32_t test_world_hash_is_equal_for_equal_worlds(void) {
    int32_t failures = 0;
    static World a, b; /* static: two worlds are 130 KB */
    world_init(&a, 3);
    world_init(&b, 3);
    world_add_entity(&a, (Vec3){ 10, 10, 5 }, 0.3f, 1.7f);
    world_add_entity(&b, (Vec3){ 10, 10, 5 }, 0.3f, 1.7f);
    for (int32_t i = 0; i < SIM_HZ; i++) {
        world_step(&a, SIM_DT_S);
        world_step(&b, SIM_DT_S);
    }
    CHECK(world_hash(&a) == world_hash(&b), "two worlds built and stepped alike hash alike");
    return failures;
}

static int32_t test_world_hash_sees_each_kind_of_state(void) {
    int32_t failures = 0;
    static World w;
    world_init(&w, 3);
    world_add_entity(&w, (Vec3){ 10, 10, 0 }, 0.3f, 1.7f);
    uint32_t before = world_hash(&w);
    w.ents[0].vel.x = nextafterf(w.ents[0].vel.x, 1);
    CHECK(world_hash(&w) != before, "the hash sees one bit of an entity's velocity");
    before = world_hash(&w);
    w.ents[0].grounded = !w.ents[0].grounded;
    CHECK(world_hash(&w) != before, "the hash sees the grounded flag");
    before = world_hash(&w);
    w.terrain.height[TERRAIN_W * TERRAIN_H - 1] += 1.0f;
    CHECK(world_hash(&w) != before, "the hash sees the last terrain post");
    before = world_hash(&w);
    rng_u32(&w.rng);
    CHECK(world_hash(&w) != before, "the hash sees a random number being drawn");
    before = world_hash(&w);
    world_add_entity(&w, (Vec3){ 0, 0, 0 }, 0, 0);
    CHECK(world_hash(&w) != before, "the hash sees an added entity, even an all-zero one");
    before = world_hash(&w);
    world_step(&w, SIM_DT_S);
    CHECK(world_hash(&w) != before, "the hash sees a step");
    return failures;
}

static int32_t test_world_hash_ignores_padding_and_unused_slots(void) {
    int32_t failures = 0;
    static World clean, dirty;
    world_init(&clean, 3);
    world_init(&dirty, 3);
    world_add_entity(&clean, (Vec3){ 1, 2, 3 }, 0.3f, 1.7f);
    world_add_entity(&dirty, (Vec3){ 1, 2, 3 }, 0.3f, 1.7f);
    size_t fields_end = offsetof(Entity, grounded) + sizeof dirty.ents[0].grounded;
    memset((uint8_t *)&dirty.ents[0] + fields_end, JUNK_BYTE, sizeof(Entity) - fields_end);
    memset(&dirty.ents[1], JUNK_BYTE, sizeof dirty.ents - sizeof dirty.ents[0]);
    CHECK(world_hash(&clean) == world_hash(&dirty), "only the fields of live entities are hashed");
    return failures;
}
