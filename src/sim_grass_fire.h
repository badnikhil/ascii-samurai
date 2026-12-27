/* sim_grass_fire: slot 12 of sim_step: what lights the grass, and who keeps out of its way. */
#ifndef SIM_GRASS_FIRE_H
#define SIM_GRASS_FIRE_H
#include "flames.h"
#include "sim.h"

void sim_grass_fire_step(Sim *sim);
bool sim_light_grass(Sim *sim, Vec2 at_m, bool with_oil); /* false: nothing there can burn */
Flames sim_flames(const Sim *sim); /* what burns now */
#endif
