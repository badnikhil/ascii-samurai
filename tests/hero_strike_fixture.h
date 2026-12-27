/* hero_strike_fixture: what the tests of hero_strike share: test_hero_strike.c,
 * test_hero_strike_stone.c. */
#ifndef HERO_STRIKE_FIXTURE_H
#define HERO_STRIKE_FIXTURE_H
#include <string.h>

#include "clock.h"
#include "sim.h"

#define MAP_POSTS 256
#define START_M 128.0f

typedef struct {
    Sim sim, twin; /* the twin has nothing in her way */
    Input in;
} Fencer;

static inline const HeroSword *sword_of(const Fencer *f);
static inline bool fencer_setup(Fencer *fixture);
static inline void fencer_teardown(Fencer *fixture);
static inline bool start_sim(Sim *sim);
static inline void add_post(Sim *sim, float radius_m, const SurfaceProps *surface);
static inline void step(Fencer *f);
static inline void cut(Fencer *f);
static inline bool come_to_strike(Fencer *f, StrikeKind kind);

static inline const HeroSword *sword_of(const Fencer *f) {
    return &f->sim.sword;
}

static inline bool fencer_setup(Fencer *fixture) {
    if (!start_sim(&fixture->sim) || !start_sim(&fixture->twin)) {
        return false;
    }
    for (int32_t i = 0; i < 10; i++) {
        step(fixture);
    }
    return true;
}

static inline void fencer_teardown(Fencer *fixture) {
    sim_shutdown(&fixture->sim);
    sim_shutdown(&fixture->twin);
}

static inline bool start_sim(Sim *sim) {
    if (!sim_init_with_terrain(sim, &(SimConfig){ .seed = 1 }, MAP_POSTS, MAP_POSTS)) {
        return false;
    }
    const Vec3 start = { START_M, START_M, 0 };
    sim_set_hero(sim, world_add_entity(&sim->world, start, 0.22f, 1.65f));
    return true;
}

/* where all her cuts come by, a step ahead of her */
static inline void add_post(Sim *sim, float radius_m, const SurfaceProps *surface) {
    const Shape post = shape_post((Vec3){ START_M + 0.92f + radius_m, START_M, 0 }, radius_m, 2);
    colliders_add(&sim->colliders, &post, surface);
}

static inline void step(Fencer *f) {
    sim_step(&f->sim, &f->in);
    sim_step(&f->twin, &f->in);
    memset(f->in.pressed, 0, sizeof f->in.pressed);
}

static inline void cut(Fencer *f) {
    f->in.pressed[ACT_ATTACK] = true;
    step(f);
}

/* steps until the blade meets something, and tells whether it was in this way */
static inline bool come_to_strike(Fencer *f, StrikeKind kind) {
    for (int32_t i = 0; i < SIM_HZ && f->sim.sword.steps_since_strike > 0; i++) {
        step(f);
    }
    return f->sim.sword.steps_since_strike == 0 && f->sim.sword.last_strike.kind == kind;
}
#endif
