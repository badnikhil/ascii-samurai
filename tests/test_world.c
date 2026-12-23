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
#define GROUND_POSTS 16 /* a 15 m square */
#define HILL_HEIGHT_M 2.0f
#define HILL_RADIUS_M 3.0f

static const Vec2 HILL_CENTRE_M = { 6, 9 };

static int32_t test_gravity_lands_on_terrain(const Terrain *flat);
static int32_t test_a_body_dropped_on_a_hill_rests_at_its_height(void);
static int32_t test_walk_covers_speed_times_time(const Terrain *flat);
static int32_t test_walk_stops_at_the_edge_of_the_terrain(const Terrain *flat);
static int32_t test_diagonal_walk_is_normalised(void);
static int32_t test_jump_apex(const Terrain *flat);
static int32_t test_world_hash_is_equal_for_equal_worlds(const Terrain *flat);
static int32_t test_world_hash_sees_each_kind_of_state(const Terrain *flat);
static int32_t test_world_hash_ignores_padding_and_unused_slots(const Terrain *flat);

/* the worlds only read the ground, so the tests share one flat square */
int32_t test_world_run(void) {
    int32_t failures = 0;
    Terrain flat;
    if (!terrain_init(&flat, GROUND_POSTS, GROUND_POSTS)) {
        CHECK(false, "terrain_init");
        return failures;
    }
    failures += test_gravity_lands_on_terrain(&flat);
    failures += test_a_body_dropped_on_a_hill_rests_at_its_height();
    failures += test_walk_covers_speed_times_time(&flat);
    failures += test_walk_stops_at_the_edge_of_the_terrain(&flat);
    failures += test_diagonal_walk_is_normalised();
    failures += test_jump_apex(&flat);
    failures += test_world_hash_is_equal_for_equal_worlds(&flat);
    failures += test_world_hash_sees_each_kind_of_state(&flat);
    failures += test_world_hash_ignores_padding_and_unused_slots(&flat);
    terrain_shutdown(&flat);
    return failures;
}

static int32_t test_gravity_lands_on_terrain(const Terrain *flat) {
    int32_t failures = 0;
    World w;
    world_init(&w, flat, 1);
    int32_t e = world_add_entity(&w, (Vec3){ 10, 10, 5 }, 0.3f, 1.7f);
    CHECK(e == 0 && w.nents == 1, "entity added");
    for (int32_t i = 0; i < 2 * SIM_HZ; i++) { /* a 5 m drop lands in about 1 s */
        world_step(&w, SIM_DT_S);
    }
    CHECK(w.ents[0].grounded && fabsf(w.ents[0].pos.z) < EPS, "lands on the flat ground");
    return failures;
}

static int32_t test_a_body_dropped_on_a_hill_rests_at_its_height(void) {
    int32_t failures = 0;
    Terrain hilly;
    if (!terrain_init(&hilly, GROUND_POSTS, GROUND_POSTS)) {
        CHECK(false, "terrain_init");
        return failures;
    }
    terrain_add_hill(&hilly, HILL_CENTRE_M, HILL_HEIGHT_M, HILL_RADIUS_M);
    World w;
    world_init(&w, &hilly, 1);
    world_add_entity(&w, (Vec3){ HILL_CENTRE_M.x, HILL_CENTRE_M.y, 5 }, 0.3f, 1.7f);
    for (int32_t i = 0; i < 2 * SIM_HZ; i++) {
        world_step(&w, SIM_DT_S);
    }
    CHECK(w.ents[0].grounded && fabsf(w.ents[0].pos.z - HILL_HEIGHT_M) < EPS,
          "a body dropped over the hill top rests at the hill's height");
    terrain_shutdown(&hilly);
    return failures;
}

static int32_t test_walk_covers_speed_times_time(const Terrain *flat) {
    int32_t failures = 0;
    World w;
    world_init(&w, flat, 1);
    world_add_entity(&w, (Vec3){ 10, 10, 0 }, 0.3f, 1.7f);
    entity_set_walk(&w.ents[0], (Vec2){ 1, 0 }, 3.0f);
    for (int32_t i = 0; i < SIM_HZ; i++) {
        world_step(&w, SIM_DT_S);
    }
    CHECK(fabsf(w.ents[0].pos.x - 13.0f) < WALK_TOLERANCE_M, "1 s at 3 m/s moves 3 m");
    return failures;
}

static int32_t test_walk_stops_at_the_edge_of_the_terrain(const Terrain *flat) {
    int32_t failures = 0;
    World w;
    world_init(&w, flat, 1);
    world_add_entity(&w, (Vec3){ 10, 10, 0 }, 0.3f, 1.7f);
    entity_set_walk(&w.ents[0], (Vec2){ 1, 1 }, 6.0f);
    for (int32_t i = 0; i < 4 * SIM_HZ; i++) { /* 4 s at 6 m/s would be far outside */
        world_step(&w, SIM_DT_S);
    }
    CHECK(w.ents[0].pos.x == flat->last_x_m && w.ents[0].pos.y == flat->last_y_m,
          "a body walking north-east stops at the terrain's last sampled coordinates");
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

static int32_t test_jump_apex(const Terrain *flat) {
    int32_t failures = 0;
    World w;
    world_init(&w, flat, 1);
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

static int32_t test_world_hash_is_equal_for_equal_worlds(const Terrain *flat) {
    int32_t failures = 0;
    World a, b;
    world_init(&a, flat, 3);
    world_init(&b, flat, 3);
    world_add_entity(&a, (Vec3){ 10, 10, 5 }, 0.3f, 1.7f);
    world_add_entity(&b, (Vec3){ 10, 10, 5 }, 0.3f, 1.7f);
    for (int32_t i = 0; i < SIM_HZ; i++) {
        world_step(&a, SIM_DT_S);
        world_step(&b, SIM_DT_S);
    }
    CHECK(world_hash(&a) == world_hash(&b), "two worlds built and stepped alike hash alike");
    return failures;
}

static int32_t test_world_hash_sees_each_kind_of_state(const Terrain *flat) {
    int32_t failures = 0;
    World w;
    world_init(&w, flat, 3);
    world_add_entity(&w, (Vec3){ 10, 10, 0 }, 0.3f, 1.7f);
    uint32_t before = world_hash(&w);
    w.ents[0].pos.x = nextafterf(w.ents[0].pos.x, 0);
    CHECK(world_hash(&w) != before, "the hash sees one bit of an entity's position");
    before = world_hash(&w);
    w.ents[0].prev.y = nextafterf(w.ents[0].prev.y, 0);
    CHECK(world_hash(&w) != before, "the hash sees one bit of its previous position");
    before = world_hash(&w);
    w.ents[0].vel.x = nextafterf(w.ents[0].vel.x, 1);
    CHECK(world_hash(&w) != before, "the hash sees one bit of its velocity");
    before = world_hash(&w);
    w.ents[0].radius_m += 0.1f;
    CHECK(world_hash(&w) != before, "the hash sees its radius");
    before = world_hash(&w);
    w.ents[0].height_m += 0.1f;
    CHECK(world_hash(&w) != before, "the hash sees its height");
    before = world_hash(&w);
    w.ents[0].grounded = !w.ents[0].grounded;
    CHECK(world_hash(&w) != before, "the hash sees the grounded flag");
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

static int32_t test_world_hash_ignores_padding_and_unused_slots(const Terrain *flat) {
    int32_t failures = 0;
    World clean, dirty;
    world_init(&clean, flat, 3);
    world_init(&dirty, flat, 3);
    world_add_entity(&clean, (Vec3){ 1, 2, 3 }, 0.3f, 1.7f);
    world_add_entity(&dirty, (Vec3){ 1, 2, 3 }, 0.3f, 1.7f);
    size_t fields_end = offsetof(Entity, grounded) + sizeof dirty.ents[0].grounded;
    memset((uint8_t *)&dirty.ents[0] + fields_end, JUNK_BYTE, sizeof(Entity) - fields_end);
    memset(&dirty.ents[1], JUNK_BYTE, sizeof dirty.ents - sizeof dirty.ents[0]);
    CHECK(world_hash(&clean) == world_hash(&dirty), "only the fields of live entities are hashed");
    return failures;
}
