/* sim_bell: a part of sim.c: the temple bell in the world: she at its rope, the villager who
 * strikes it on the last night of the year, and what answers a blow: the snow on the roof of its
 * tower, grass and cloth, deer and people. The snow on the trees looks at the ring itself
 * (snow_trees.c), and so do water and air in the picture (look_bell.c). */
#ifndef SIM_BELL_H
#define SIM_BELL_H
#include "sim.h"

/* E near the rope: she goes to it, takes it, hauls the beam back as long as E is held, and lets go.
 * Returns the keys that are left for her. */
Input sim_bell_input(Sim *sim, const Input *in);
void sim_bell_lean(const Sim *sim, HeroStance *stance);
/* her arms, after those of the sword; how far they are taken, 0..1 */
float sim_bell_arms(Sim *sim);
void sim_bell_folk_arms(Sim *sim); /* after villagers_pose */
void sim_bell_step(Sim *sim);      /* slot 13, before sim_snow_step */
#endif
