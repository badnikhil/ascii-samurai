/* bodies_fixture: what the three bodies test files share. Small worlds built
 * in place (a level plane, an incline), the reference stone of the task (0.3 kg,
 * 3 cm: granite), and the energy a test compares before and after. */
#ifndef BODIES_FIXTURE_H
#define BODIES_FIXTURE_H
#include <math.h>
#include <stdint.h>
#include <string.h>

#include "bodies.h"

#define FIXTURE_HZ 60
#define FIXTURE_DT_S (1.0f / FIXTURE_HZ)
#define FIXTURE_CAPACITY 64
#define FIXTURE_X_M 20.0f /* where tests put things: well inside the terrain */
#define FIXTURE_Y_M 20.0f
#define STONE_RADIUS_M 0.03f
#define STONE_MASS_KG 0.3f
#define VACUUM_KGM3 0.0f

int32_t test_bodies_flight_run(void);  /* tests/test_bodies_flight.c */
int32_t test_bodies_contact_run(void); /* tests/test_bodies_contact.c */

static inline void fixture_level(Terrain *t, float height_m) {
    for (int32_t i = 0; i < TERRAIN_W * TERRAIN_H; i++) {
        t->height[i] = height_m;
    }
}

/* a plane rising east: bilinear interpolation of a linear height is exact */
static inline void fixture_incline(Terrain *t, float rise_per_m) {
    for (int32_t i = 0; i < TERRAIN_W * TERRAIN_H; i++) {
        t->height[i] = rise_per_m * (float)(i % TERRAIN_W);
    }
}

typedef struct {
    Terrain ground; /* level at height 0 until the test reshapes it */
    SurfaceProps props;
    SurfaceQuery surface; /* all of the ground is `props` */
    Bodies bodies;
} BodiesFixture;

/* false (already reported) when the pool cannot be allocated; pair with fixture_close */
static inline bool fixture_open(BodiesFixture *f, SurfaceProps props, float air_density_kgm3) {
    fixture_level(&f->ground, 0);
    f->props = props;
    f->surface = surface_uniform(&f->props);
    return bodies_init(&f->bodies, &(BodiesConfig){ FIXTURE_CAPACITY, air_density_kgm3 });
}

static inline void fixture_close(BodiesFixture *f) {
    bodies_shutdown(&f->bodies);
}

static inline void fixture_step(BodiesFixture *f) {
    bodies_step(&f->bodies, &f->ground, &f->surface, FIXTURE_DT_S);
}

static inline void fixture_run(BodiesFixture *f, int32_t steps) {
    for (int32_t i = 0; i < steps; i++) {
        fixture_step(f);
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

static inline bool fixture_near(double value, double expected, double tolerance) {
    return fabs(value - expected) <= tolerance; /* false for NaN */
}

static inline bool fixture_within(double value, double expected, double fraction) {
    return fabs(value - expected) <= fabs(expected) * fraction;
}
#endif
