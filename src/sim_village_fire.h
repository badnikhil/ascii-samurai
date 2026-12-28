/* sim_village_fire: what goes on between burning houses: brands in the wind, water out of pails,
 * and walls that are gone, so that one can walk in. */
#ifndef SIM_VILLAGE_FIRE_H
#define SIM_VILLAGE_FIRE_H
#include "sim.h"

void sim_village_fire_step(Sim *sim); /* after sim_roof_fire_step */
#endif
