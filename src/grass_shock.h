/* grass_shock: the ring of air of a stopped blow runs through the grass (shock.h) */
#ifndef GRASS_SHOCK_H
#define GRASS_SHOCK_H
#include "grass.h"
#include "shock.h"

/* pushes the sway of the awake tufts that it is passing; grass_step carries it on */
void grass_feel_shock(Grass *grass, const Shock *shock, float dt_s);
#endif
