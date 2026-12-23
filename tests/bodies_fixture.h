/* bodies_fixture: what the bodies test files share. A level ground the test
 * reshapes, an empty pool, the reference stone (0.3 kg, 3 cm: granite), and the
 * energy a test compares before and after. */
#ifndef BODIES_FIXTURE_H
#define BODIES_FIXTURE_H
#include <math.h>
#include <stdint.h>

#include "bodies.h"
#include "check.h"
#include "clock.h"
#include "physics_constants.h"
#include "world.h"

#define FIXTURE_POSTS 128 /* per axis */
#define FIXTURE_CAPACITY 64
#define FIXTURE_X_M 20.0f /* where tests put things: well inside the terrain */
#define FIXTURE_Y_M 20.0f
#define STONE_RADIUS_M 0.03f
#define STONE_MASS_KG 0.3f
#define VACUUM_KGM3 0.0f

typedef struct {
    Terrain ground; /* level at height 0 until the test reshapes it */
    SurfaceProps props;
    SurfaceQuery surface; /* all of the ground is `props` */
    Bodies bodies;
} BodiesFixture;

/* hard soil, in a vacuum */
static inline bool fixture_setup(BodiesFixture *fixture) {
    fixture->props = SURFACE_HARD_SOIL;
    fixture->surface = surface_uniform(&fixture->props);
    return terrain_init(&fixture->ground, FIXTURE_POSTS, FIXTURE_POSTS) &&
           bodies_init(&fixture->bodies, &(BodiesConfig){ .capacity = FIXTURE_CAPACITY,
                                                          .air_density_kgm3 = VACUUM_KGM3 });
}

static inline void fixture_teardown(BodiesFixture *fixture) {
    bodies_shutdown(&fixture->bodies);
    terrain_shutdown(&fixture->ground);
}

FIXTURE(BodiesFixture, fixture_setup, fixture_teardown)

/* for the bodies added from now on */
static inline void fixture_fill_with_air(BodiesFixture *f) {
    f->bodies.air_density_kgm3 = AIR_DENSITY_KGM3;
}

/* a plane rising east: bilinear interpolation of a linear height is exact */
static inline void fixture_incline(BodiesFixture *f, float rise_per_m) {
    for (int32_t i = 0; i < FIXTURE_POSTS * FIXTURE_POSTS; i++) {
        f->ground.height[i] = rise_per_m * (float)(i % FIXTURE_POSTS);
    }
}

/* the hill of the game's scene */
static inline void fixture_hill(BodiesFixture *f) {
    terrain_add_hill(&f->ground, (Vec2){ 64, 64 }, 2.5f, 9);
}

static inline void fixture_run(BodiesFixture *f, int32_t steps) {
    for (int32_t i = 0; i < steps; i++) {
        bodies_step(&f->bodies, &(BodySurroundings){ &f->ground, &f->surface, NULL }, SIM_DT_S);
    }
}

/* the stone with its lowest point `above_ground_m` over level ground at height 0 */
static inline BodySpawn fixture_stone(float above_ground_m) {
    Vec3 centre = { FIXTURE_X_M, FIXTURE_Y_M, above_ground_m + STONE_RADIUS_M };
    return body_spawn_sphere(centre, STONE_RADIUS_M, STONE_MASS_KG);
}

static inline float fixture_speed_mps(const Bodies *b, BodyId id) {
    return sqrtf(b->vel_x[id] * b->vel_x[id] + b->vel_y[id] * b->vel_y[id] +
                 b->vel_z[id] * b->vel_z[id]);
}

static inline float fixture_spin_rad_s(const Bodies *b, BodyId id) {
    return sqrtf(b->spin_x[id] * b->spin_x[id] + b->spin_y[id] * b->spin_y[id] +
                 b->spin_z[id] * b->spin_z[id]);
}

/* kinetic (translation + rotation) + potential, in double so the sum itself adds no error */
static inline double fixture_energy_j(const Bodies *b, BodyId id) {
    double speed = (double)fixture_speed_mps(b, id), spin = (double)fixture_spin_rad_s(b, id);
    double rim = spin * (double)b->radius_m[id];
    double turning = b->roll_factor[id] > 0 ? 0.5 * rim * rim / (double)b->roll_factor[id] : 0;
    double height = (double)GRAVITY_MPS2 * (double)b->pos_z[id];
    return (double)b->mass_kg[id] * (0.5 * speed * speed + turning + height);
}
#endif
