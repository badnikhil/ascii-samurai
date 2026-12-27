#include "sim_wood.h"

void sim_wood_step(Sim *sim) {
    const HeroSword *sword = &sim->sword;
    const bool has_her = sim->hero_entity != SIM_NO_HERO;
    const bool strikes = has_her && !sim->duel.runs && sword->steps_since_strike == 0;
    const Vec3 tip_by = vec3_sub(sword->sweep.tip, sword->sweep.prev_tip);
    const WoodAround around = { .village = &sim->village,
                                .terrain = &sim->terrain,
                                .colliders = &sim->colliders,
                                .strike = strikes ? &sword->last_strike : NULL,
                                .blade_mps = vec3_scale(tip_by, 1 / SIM_DT_S),
                                .her = has_her ? &sim->world.ents[sim->hero_entity].pos : NULL };
    wood_step(&sim->wood, &around, SIM_DT_S);
}
