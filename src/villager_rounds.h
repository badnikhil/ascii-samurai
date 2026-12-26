/* villager_rounds: where somebody goes next for what he has to do at this hour. */
#ifndef VILLAGER_ROUNDS_H
#define VILLAGER_ROUNDS_H
#include "villagers.h"

/* the spot for the round he is at; his home when there is no other */
int32_t villager_round_spot(const Villagers *all, const Villager *v,
                            const VillagersAround *around);
/* The nearest seat. In the rain some run home, whatever the way; others to the nearest roof, and
 * look out from under it. */
int32_t villager_dry_spot(const Villagers *all, const Villager *v, const VillagersAround *around);
int32_t villager_first_round(const Villagers *all, const Villager *v);
/* One who was put at his spot by the hour, but whose work is mostly walking: somewhere on his way
 * instead, near the middle of the village, as if he had been going all along. */
void villager_put_on_way(const Villagers *all, Villager *v, const VillagersAround *around);
#endif
