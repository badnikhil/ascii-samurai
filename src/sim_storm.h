/* sim_storm: what lightning and thunder do to the world: the tree that was struck burns until the
 * rain puts it out; thunder pushes through grass, cloth and lanterns when it arrives, and frightens
 * the deer. */
#ifndef SIM_STORM_H
#define SIM_STORM_H
#include "sim.h"

void sim_storm_step(Sim *sim); /* after the weather and the wind of the step */
void sim_storm_strike(Sim *sim, Vec2 near_m); /* now, whatever the weather: for scenes and takes */
#endif
