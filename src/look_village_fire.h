/* look_village_fire: burning brands in the air and on the roofs, and the water that the villagers
 * throw, as letters. */
#ifndef LOOK_VILLAGE_FIRE_H
#define LOOK_VILLAGE_FIRE_H
#include "look_scene.h"

struct Sim;

/* with the letters of a blow, after look_swim_drops */
void look_village_fire(LookScene *look, const struct Sim *sim);
#endif
