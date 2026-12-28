/* sim_screens: a part of sim.c: what goes through the paper doors of the village (screens.h): her
 * blade along the line in which its way crosses the door, arrows, stones, rain and fire. */
#ifndef SIM_SCREENS_H
#define SIM_SCREENS_H
#include "sim.h"

/* slot 13, after the step of the wood */
void sim_screens_step(Sim *sim);
/* something goes through the paper at `at` and tears a hole of that radius; if it burns the paper
 * catches. false: no paper is there any more, or never was */
bool sim_screens_pierce(Sim *sim, Vec3 at, float radius_m, bool burns);
#endif
