/* sim_fixture: what the tests of sim share: test_sim.c, test_sim_throw.c, test_sim_shore.c,
 * test_sim_grass.c. */
#ifndef SIM_FIXTURE_H
#define SIM_FIXTURE_H
#include <math.h>
#include <stddef.h>
#include <stdio.h>

#include "sim.h"

#define TEST_SEED 7u
#define OTHER_SEED 8u
#define FLAT_X_M 10.0f /* a new sim's ground is level at z = 0 */
#define FLAT_Y_M 11.0f
#define BODY_RADIUS_M 0.3f
#define BODY_HEIGHT_M 1.7f
#define SMALL_POSTS_X 24 /* enough ground for every walk below */
#define SMALL_POSTS_Y 20

static const SimConfig TEST_CONFIG = { .seed = TEST_SEED };

typedef struct {
    Sim sim, other_seed;
} SmallSims;

static inline bool small_sims_setup(SmallSims *fixture);
static inline void small_sims_teardown(SmallSims *fixture);
static inline int32_t add_hero_on_flat_ground(Sim *sim);
static inline void step_n(Sim *sim, const Input *in, int32_t steps);

static inline bool small_sims_setup(SmallSims *fixture) {
    const SimConfig other_config = { .seed = OTHER_SEED };
    return sim_init_with_terrain(&fixture->sim, &TEST_CONFIG, SMALL_POSTS_X, SMALL_POSTS_Y) &&
           sim_init_with_terrain(&fixture->other_seed, &other_config, SMALL_POSTS_X, SMALL_POSTS_Y);
}

static inline void small_sims_teardown(SmallSims *fixture) {
    sim_shutdown(&fixture->sim);
    sim_shutdown(&fixture->other_seed);
}

static inline int32_t add_hero_on_flat_ground(Sim *sim) {
    Vec3 start = { FLAT_X_M, FLAT_Y_M, 0 };
    int32_t hero = world_add_entity(&sim->world, start, BODY_RADIUS_M, BODY_HEIGHT_M);
    sim_set_hero(sim, hero);
    return hero;
}

static inline void step_n(Sim *sim, const Input *in, int32_t steps) {
    for (int32_t i = 0; i < steps; i++) {
        sim_step(sim, in);
    }
}
#endif
