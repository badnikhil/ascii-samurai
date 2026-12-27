/* villager_pole: a pail of water at each end of a pole over the shoulder. The pole is a spring: it
 * gives under the pails, and goes up and down with his steps and as he rises with them. */
#ifndef VILLAGER_POLE_H
#define VILLAGER_POLE_H
#include "villagers.h"

/* dt_s 0: all at rest */
void villager_pole_hold(Villager *v, const Terrain *terrain, float dt_s);
float villager_pail_fill(const Villager *v); /* 0 empty .. 1 full: to the well and home from it */
float villager_pole_twist_rad(const Villager *v); /* to the well at his left, as he draws */
float villager_pole_bow_rad(const Villager *v);
#endif
