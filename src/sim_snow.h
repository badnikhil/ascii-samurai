/* sim_snow: what moves the snow that lies on things: trees, roofs and flames of the whole world. */
#ifndef SIM_SNOW_H
#define SIM_SNOW_H
#include "sim.h"

/* after sim_wood_step; centre_m: where the action is */
void sim_snow_step(Sim *sim, Vec2 centre_m);
/* so tall a grass would slow her as much as the snow she wades through; 0: she walks over it */
float sim_snow_as_grass_m(const Sim *sim, Vec2 at_m);
uint32_t sim_snow_hash(uint32_t hash, const Sim *sim); /* `hash` while none has come off anything */
#endif
