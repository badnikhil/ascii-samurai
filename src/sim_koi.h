/* sim_koi: a part of sim.c: she and the koi. The sit key kneels her down at the edge of a pond;
 * from then on the keys move her hand and not her. */
#ifndef SIM_KOI_H
#define SIM_KOI_H
#include "sim.h"

/* what is left for the rest of her after her hand has had its share */
Input sim_koi_input(Sim *sim, const Input *in);
void sim_koi_body(Sim *sim); /* after the gait's step: her joints while she kneels */
void sim_koi_step(Sim *sim); /* her hand and the fish */
void sim_knocker_step(Sim *sim); /* the bamboo that pours into the pond */
#endif
