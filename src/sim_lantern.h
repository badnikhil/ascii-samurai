/* sim_lantern: she and the lanterns on the river. At the edge of one she kneels (ACT_INTERACT),
 * holds a small paper lantern before her, lights it, lowers it onto the water and lets it go; then
 * she gets up. Keys that move her end it before. */
#ifndef SIM_LANTERN_H
#define SIM_LANTERN_H
#include "sim.h"

/* what is left of the keys for the rest of her */
Input sim_lantern_input(Sim *sim, const Input *in);
void sim_lantern_body(Sim *sim);  /* after the gait, before the sword */
void sim_lanterns_step(Sim *sim); /* with the other things on the water */
#endif
