/* bodies_yard: what the tests of bodies in company share: a pool whose bodies meet, colliders to
 * stand in their way, and the stones they are done with. */
#ifndef BODIES_YARD_H
#define BODIES_YARD_H
#include "bodies_fixture.h"

#define R 0.05f /* the stones of these tests */
#define MASS_KG 1.4f
#define POOL 256
#define OVERLAP_LIMIT_M 2.5e-3f /* a twentieth of a radius */

typedef struct {
    BodiesFixture base; /* its pool is one whose bodies meet */
    Colliders colliders;
} Yard;

static inline bool yard_setup(Yard *fixture) {
    bool has_base = fixture_setup(&fixture->base);
    bodies_shutdown(&fixture->base.bodies);
    return has_base && colliders_init(&fixture->colliders, 16) &&
           bodies_init(&fixture->base.bodies, &(BodiesConfig){ .capacity = POOL, .meet = true });
}

static inline void yard_teardown(Yard *fixture) {
    colliders_shutdown(&fixture->colliders);
    fixture_teardown(&fixture->base);
}

static inline void run(Yard *yard, int32_t steps) {
    BodySurroundings around = { &yard->base.ground, &yard->base.surface, &yard->colliders };
    for (int32_t i = 0; i < steps; i++) {
        bodies_step(&yard->base.bodies, &around, SIM_DT_S);
    }
}

/* granite against granite */
static inline BodyId throw_stone(Yard *yard, Vec3 from, Vec3 vel_mps) {
    BodySpawn stone = body_spawn_sphere(from, R, MASS_KG);
    stone.vel_mps = vel_mps;
    stone.restitution = 0.8f;
    stone.friction = 0.65f;
    return bodies_add(&yard->base.bodies, &stone);
}

static inline BodyId add_elastic(Yard *yard, Vec3 from, Vec3 vel_mps) {
    BodySpawn ball = body_spawn_sphere(from, R, 1);
    ball.vel_mps = vel_mps;
    ball.restitution = 1;
    ball.friction = 0;
    return bodies_add(&yard->base.bodies, &ball);
}

static inline ColliderId stand(Yard *yard, Shape shape, const SurfaceProps *surface) {
    ColliderId id = colliders_add(&yard->colliders, &shape, surface);
    CHECK(id != COLLIDER_NONE);
    return id;
}

static inline Vec3 velocity(const Bodies *b, BodyId id) {
    return (Vec3){ b->vel_x[id], b->vel_y[id], b->vel_z[id] };
}

static inline Vec3 position(const Bodies *b, BodyId id) {
    return bodies_pos_at(b, id, 1);
}

static inline float gap_between(const Bodies *b, BodyId one, BodyId other) {
    return vec3_len(vec3_sub(position(b, one), position(b, other))) - b->radius_m[one] -
           b->radius_m[other];
}

static inline double energy_of_all_j(const Bodies *b) {
    double sum = 0;
    for (BodyId id = 0; id < b->slot_end; id++) {
        sum += b->flags[id] & BODY_ALIVE ? fixture_energy_j(b, id) : 0;
    }
    return sum;
}

FIXTURE(Yard, yard_setup, yard_teardown)
#endif
