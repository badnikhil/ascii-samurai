/* villager_fire: what somebody of the village does when something burns loose near him: he stops,
 * turns to it, backs away or runs until he is far enough, and watches until it is out. */
#ifndef VILLAGER_FIRE_H
#define VILLAGER_FIRE_H
#include "villagers.h"

/* sets `does`; after he has minded her */
void villager_mind_fire(Villager *v, const VillagersAround *around);
/* over the ground, before he makes room for others */
Vec2 villager_from_fire(const Villager *v);
#endif
