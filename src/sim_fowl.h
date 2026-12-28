/* sim_fowl: a part of sim.c: tells the birds of all that may put them up, and lets the water
 * splash where a heron strikes. */
#ifndef SIM_FOWL_H
#define SIM_FOWL_H
#include "sim.h"

void sim_fowl_settle(Sim *sim); /* once everything solid is there */
void sim_fowl_step(Sim *sim);
#endif
