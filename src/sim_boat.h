/* sim_boat: a part of sim.c: the boat on the lake in the simulation, and she in it. */
#ifndef SIM_BOAT_H
#define SIM_BOAT_H
#include "sim.h"

/* she stands on her feet and does nothing with her hands that E could get in the way of */
bool sim_hands_are_free(const Sim *sim);

/* puts it at the shore of the lake, on the side of the village, its bow over the water; nowhere
 * where the land has no lake */
void sim_boat_lay(Sim *sim);
/* her keys: get in and out, row. Returns those that are left for her. On the boat `move` is a way
 * over the ground as ever: ahead is where the bow points. */
Input sim_boat_input(Sim *sim, const Input *in);
void sim_boat_step(Sim *sim);  /* the water, the wind and she move it */
void sim_boat_carry(Sim *sim); /* after the bodies: she is where it is */
void sim_boat_body(Sim *sim);  /* her joints, after her gait's */
#endif
