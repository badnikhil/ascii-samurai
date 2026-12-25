/* world_fixture: what the tests of world share: test_world.c, test_world_solids.c. */
#ifndef WORLD_FIXTURE_H
#define WORLD_FIXTURE_H
#include <math.h>
#include <stddef.h>

#include "check.h"

#include "clock.h"
#include "world.h"

#define SEED 1
#define EPS_M 1e-3f
#define WALK_TOLERANCE_M 0.01f
#define POSTS_X 24
#define POSTS_Y 20
#define FLAT_X_M 10.0f
#define FLAT_Y_M 11.0f
#define RADIUS_M 0.3f
#define HEIGHT_M 1.7f
#define WALK_MPS 3.0f

typedef struct {
    Terrain terrain; /* flat until a test raises it */
    Colliders colliders;
    World world;
} Ground;

static inline bool ground_setup(Ground *fixture);
static inline void ground_teardown(Ground *fixture);
static inline Entity *add_marker(World *world, Vec3 at);
static inline void step_times(Ground *ground, int32_t steps);
static inline void stand(Ground *ground, Shape shape);
static inline void walk(Entity *e, Vec2 way, float speed_mps);

static inline bool ground_setup(Ground *fixture) {
    if (!terrain_init(&fixture->terrain, POSTS_X, POSTS_Y) ||
        !colliders_init(&fixture->colliders, 8)) {
        return false;
    }
    world_init(&fixture->world, SEED);
    return true;
}

static inline void ground_teardown(Ground *fixture) {
    colliders_shutdown(&fixture->colliders);
    terrain_shutdown(&fixture->terrain);
}

static inline Entity *add_marker(World *world, Vec3 at) {
    int32_t index = world_add_entity(world, at, RADIUS_M, HEIGHT_M);
    return &world->ents[index];
}

static inline void step_times(Ground *ground, int32_t steps) {
    for (int32_t i = 0; i < steps; i++) {
        world_step(&ground->world, &ground->terrain, &ground->colliders, SIM_DT_S);
    }
}

static inline void stand(Ground *ground, Shape shape) {
    CHECK(colliders_add(&ground->colliders, &shape, &SURFACE_WOOD) != COLLIDER_NONE);
}

/* sideways at that speed from now on, whatever it does up and down */
static inline void walk(Entity *e, Vec2 way, float speed_mps) {
    const Vec2 vel = vec2_scale(way, speed_mps / fmaxf(vec2_len(way), 1));
    e->vel.x = vel.x;
    e->vel.y = vel.y;
}
#endif
