/* sim_horse: a part of sim.c: the horse in the simulation, she beside it and on it. */
#ifndef SIM_HORSE_H
#define SIM_HORSE_H
#include "sim.h"

/* her keys, first of all: whistle, mount, ride. Returns those that are left for her. */
Input sim_ride_input(Sim *sim, const Input *in);
void sim_horse_step(Sim *sim); /* with those who decide, slot 5 */
void sim_ride_carry(Sim *sim); /* after the bodies: she is where the saddle is */
void sim_ride_body(Sim *sim);  /* her joints, after her gait's */
void sim_horse_treads(Sim *sim); /* what its hooves do to ground and water, slot 11 */
uint32_t sim_horse_hash(const Sim *sim, uint32_t hash);
#endif
