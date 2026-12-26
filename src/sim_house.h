/* sim_house: a part of sim.c: she and the house she goes into (house.h, hero_seiza.h). */
#ifndef SIM_HOUSE_H
#define SIM_HOUSE_H
#include "sim.h"

/* at the start of a step: the door and what she wants there. Returns the keys that are left. */
Input sim_house_step(Sim *sim, const Input *in);
/* after her gait and her sword: her hand on the door, her knees on the floor */
void sim_house_pose(Sim *sim);
/* her trunk while her hand is on the door */
void sim_house_lean(const Sim *sim, HeroStance *stance);
#endif
