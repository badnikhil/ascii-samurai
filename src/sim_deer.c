#include "sim_deer.h"

#include "sim_grass_fire.h"

void sim_deer_step(Sim *sim) {
    const bool has_her = sim->hero_entity != SIM_NO_HERO;
    const HeroSword *sword = &sim->sword;
    const bool is_put_away = sword->move == MOVE_SHEATHED || sword->move == MOVE_SHEATHE;
    deer_step(&sim->deer, &sim->bodies,
              &(DeerSurroundings){ .land = sim_land(sim),
                                   .colliders = &sim->colliders,
                                   .wind = &sim->wind,
                                   .her = has_her ? &sim->world.ents[sim->hero_entity] : NULL,
                                   .her_bow = sim->bow.depth,
                                   .she_is_armed = has_her && !is_put_away,
                                   .she_cuts = has_her && hero_sword_in_cut(sword),
                                   .she_strikes = has_her && sword->steps_since_strike == 0 &&
                                                  sword->last_strike.kind != STRIKE_NONE,
                                   .flames = sim_flames(sim),
                                   .daylight = deer_daylight(sky_light_ground_lux(&sim->sky)),
                                   .hour = clock_hour(&sim->clock),
                                   .sun_up = sim->sky.sun_dir.z,
                                   .dt_s = SIM_DT_S });
}
