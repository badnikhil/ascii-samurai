/* sim_whet: a part of sim.c: she kneels down at water, sharpens her sword there (whetstone.h) and
 * gets up again. Meanwhile her legs and the ordinary moves of her sword rest. */
#ifndef SIM_WHET_H
#define SIM_WHET_H
#include "sim.h"

/* the keys, before anything else of hers; E at a shore begins it */
void sim_whet_keys(Sim *sim, const Input *in);
/* slot 7, after her gait and instead of her sword */
void sim_whet_body_step(Sim *sim, const SwordSurroundings *around);
#endif
