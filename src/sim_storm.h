/* sim_storm: what lightning and thunder do to the world. A tree bursts and burns till the rain puts
 * it out, dry thatch catches at the ridge, a banner's pole splinters, wet ground flies up in steam
 * and keeps a black star. Thunder pushes through grass, cloth and lanterns when it arrives, and
 * frightens animals and villagers. And her power to send a bolt (MOVE_POINTS), while it rains. */
#ifndef SIM_STORM_H
#define SIM_STORM_H
#include "sim.h"

void sim_storm_step(Sim *sim); /* after the weather and the wind of the step */
void sim_storm_strike(Sim *sim, Vec2 near_m); /* now, whatever the weather: for scenes and takes */
#endif
