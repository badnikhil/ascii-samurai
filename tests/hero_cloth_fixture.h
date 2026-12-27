/* hero_cloth_fixture: what the tests of hero_cloth share: test_hero_cloth.c,
 * test_hero_cloth_rest.c. */
#ifndef HERO_CLOTH_FIXTURE_H
#define HERO_CLOTH_FIXTURE_H
#include <string.h>

#include "hakama_cloth.h"
#include "sim.h"
#include "view_grounds.h"

#define COLS HAKAMA_COLS
#define HEM_ROW (HAKAMA_ROWS - 1)

typedef struct {
    Sim sim;
    Input input;
} Dancer;

static inline bool dancer_setup(Dancer *fixture);
static inline void dancer_teardown(Dancer *fixture);
static inline void dance(Dancer *dancer, float seconds, Vec2 move);
static inline float fastest_mps(const Cloth *cloth);

static inline bool dancer_setup(Dancer *fixture) {
    ground_level(&fixture->sim, 0);
    fixture->input = (Input){ 0 };
    fixture->input.held[ACT_RUN] = true;
    sim_set_hero(&fixture->sim,
                 world_add_entity(&fixture->sim.world, (Vec3){ 60, 50, 0 }, 0.3f, 1.7f));
    wind_set_mean(&fixture->sim.wind, (Vec2){ 0, 0 });
    return true;
}

static inline void dancer_teardown(Dancer *fixture) {
    sim_shutdown(&fixture->sim);
}

static inline void dance(Dancer *dancer, float seconds, Vec2 move) {
    dancer->input.move = move;
    for (int32_t i = 0; i < (int32_t)(seconds * SIM_HZ + 0.5f); i++) {
        sim_step(&dancer->sim, &dancer->input);
        memset(dancer->input.pressed, 0, sizeof dancer->input.pressed);
    }
}

static inline float fastest_mps(const Cloth *cloth) {
    float most = 0;
    for (int32_t i = 0; i < cloth->node_count; i++) {
        most = fmaxf(most, vec3_len(vec3_sub(cloth->pos[i], cloth->prev[i])) * SIM_HZ);
    }
    return most;
}
#endif
