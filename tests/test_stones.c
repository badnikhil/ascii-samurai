#include "check.h"

#include <math.h>

#include "clock.h"
#include "stones.h"

#define POSTS 48
#define START_X_M 10.0f
#define START_Y_M 21.0f
#define HAND_HEIGHT_M 1.5f
#define STONE_RADIUS_M 0.05f
#define LONG_ENOUGH_S 30

typedef struct {
    Terrain terrain; /* level */
    World world;
    Stones stones;
    const Entity *thrower;
} Meadow;

static bool meadow_setup(Meadow *fixture);
static void meadow_teardown(Meadow *fixture);
static void step_times(Meadow *meadow, int32_t steps);
static const Entity *stone_entity(const Meadow *meadow, BodyId id);

static const Vec2 EAST = { 1, 0 }, NORTH = { 0, 1 };

FIXTURE(Meadow, meadow_setup, meadow_teardown)

/* 45 degrees up: a tap leaves at 4 m/s, a full charge (1 s or more) at 12, half of it at 8 */
TEST_F(Meadow, throw_speed_grows_with_the_charge) {
    const float charge_s[] = { 0, 0.5f, 1, 5 }, speed_mps[] = { 4, 8, 12, 12 };
    for (int32_t i = 0; i < 4; i++) {
        stones_throw(&fixture->stones, &fixture->world, fixture->thrower, NORTH, charge_s[i]);
        CHECK_NEAR(fixture->stones.bodies.vel_x[i], 0, 0);
        CHECK_NEAR(fixture->stones.bodies.vel_y[i], speed_mps[i] / sqrtf(2), 1e-5);
        CHECK_NEAR(fixture->stones.bodies.vel_z[i], speed_mps[i] / sqrtf(2), 1e-5);
    }
}

TEST_F(Meadow, stone_leaves_the_hand_with_the_throwers_velocity_added) {
    fixture->world.ents[0].vel = (Vec3){ 3, -2, 1 };
    stones_throw(&fixture->stones, &fixture->world, fixture->thrower, EAST, 0);
    Vec3 hand = bodies_pos_at(&fixture->stones.bodies, 0, 1);
    float each_way_mps = 4 / sqrtf(2);
    CHECK_NEAR(hand.x, START_X_M, 0);
    CHECK_NEAR(hand.y, START_Y_M, 0);
    CHECK_NEAR(hand.z, HAND_HEIGHT_M, 1e-6);
    CHECK_NEAR(fixture->stones.bodies.vel_x[0], 3 + each_way_mps, 1e-5);
    CHECK_NEAR(fixture->stones.bodies.vel_y[0], -2, 0);
    CHECK_NEAR(fixture->stones.bodies.vel_z[0], 1 + each_way_mps, 1e-5);
}

/* the entity stands on its lowest point and moves between the same two positions as the body */
TEST_F(Meadow, entity_follows_its_stone_at_both_ends_of_the_step) {
    stones_throw(&fixture->stones, &fixture->world, fixture->thrower, EAST, 1);
    step_times(fixture, 20);
    const Entity *shown = stone_entity(fixture, 0);
    Vec3 now = bodies_pos_at(&fixture->stones.bodies, 0, 1);
    Vec3 before = bodies_pos_at(&fixture->stones.bodies, 0, 0);
    CHECK_NEAR(shown->pos.x, now.x, 0);
    CHECK_NEAR(shown->pos.z, now.z - STONE_RADIUS_M, 1e-6);
    CHECK_NEAR(shown->prev.x, before.x, 0);
    CHECK_NEAR(shown->prev.z, before.z - STONE_RADIUS_M, 1e-6);
    CHECK(shown->pos.x > shown->prev.x);
    CHECK(!shown->grounded);
}

TEST_F(Meadow, thrown_stone_comes_to_rest_on_the_ground_ahead) {
    stones_throw(&fixture->stones, &fixture->world, fixture->thrower, EAST, 1);
    step_times(fixture, LONG_ENOUGH_S * SIM_HZ);
    const Entity *shown = stone_entity(fixture, 0);
    CHECK_INT(fixture->stones.bodies.awake_count, 0);
    CHECK(shown->grounded);
    CHECK_NEAR(shown->pos.z, 0, 1e-5);
    CHECK_NEAR(shown->pos.y, START_Y_M, 0);
    CHECK(shown->pos.x > START_X_M + 15); /* the flight alone is 16 m */
}

TEST_F(Meadow, newest_stone_replaces_the_oldest) {
    for (int32_t i = 0; i < STONES_MAX; i++) {
        stones_throw(&fixture->stones, &fixture->world, fixture->thrower, EAST, 0);
        step_times(fixture, 1);
    }
    CHECK_INT(fixture->world.nents, 1 + STONES_MAX);
    const Vec3 second_oldest = bodies_pos_at(&fixture->stones.bodies, 1, 1);
    stones_throw(&fixture->stones, &fixture->world, fixture->thrower, EAST, 0);
    CHECK_INT(fixture->world.nents, 1 + STONES_MAX);
    CHECK_INT(fixture->stones.bodies.count, STONES_MAX);
    CHECK_NEAR(bodies_pos_at(&fixture->stones.bodies, 0, 1).x, START_X_M, 0);
    CHECK_NEAR(bodies_pos_at(&fixture->stones.bodies, 1, 1).x, second_oldest.x, 0);
}

TEST_F(Meadow, stone_flies_on_when_the_world_has_no_room_to_show_it) {
    while (fixture->world.nents < MAX_ENTITIES) {
        world_add_entity(&fixture->world, (Vec3){ 0, 0, 0 }, 1, 1);
    }
    stones_throw(&fixture->stones, &fixture->world, fixture->thrower, EAST, 0);
    step_times(fixture, 10);
    CHECK(fixture->stones.bodies.pos_x[0] > START_X_M);
    CHECK_NEAR(fixture->world.ents[0].pos.x, START_X_M, 0);
}

static bool meadow_setup(Meadow *fixture) {
    if (!terrain_init(&fixture->terrain, POSTS, POSTS) || !stones_init(&fixture->stones)) {
        return false;
    }
    world_init(&fixture->world, &fixture->terrain, 1);
    int32_t thrower =
        world_add_entity(&fixture->world, (Vec3){ START_X_M, START_Y_M, 0 }, 0.3f, 1.7f);
    fixture->thrower = &fixture->world.ents[thrower];
    return true;
}

static void meadow_teardown(Meadow *fixture) {
    stones_shutdown(&fixture->stones);
    terrain_shutdown(&fixture->terrain);
}

static void step_times(Meadow *meadow, int32_t steps) {
    for (int32_t i = 0; i < steps; i++) {
        world_step(&meadow->world, SIM_DT_S);
        stones_step(&meadow->stones, &meadow->world, SIM_DT_S);
    }
}

static const Entity *stone_entity(const Meadow *meadow, BodyId id) {
    return &meadow->world.ents[meadow->stones.entity_of[id]];
}
