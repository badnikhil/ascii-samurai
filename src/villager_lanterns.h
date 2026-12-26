/* villager_lanterns: the lanterns on the posts of the village and who sees to them: he lights them
 * one after the other in the evening, and in the morning goes round again and puts them out. */
#ifndef VILLAGER_LANTERNS_H
#define VILLAGER_LANTERNS_H
#include "villagers.h"

bool villager_is_evening(const VillagersAround *around);
/* whether it is time for them and there is one left to be lit, or to be put out */
bool villager_lanterns_wait(const Villagers *all, const VillagersAround *around);
/* the spot at the nearest of those; -1 when there is none */
int32_t villager_lantern_next(const Villagers *all, const Villager *v,
                              const VillagersAround *around);
void villager_lantern_tell(Villagers *all, const VillagersAround *around, int32_t post, bool burns);
/* Once a step, before anybody decides. A clock that has jumped into the night finds them lit. One
 * that nobody put out has burnt down some time in the morning, each at its own. */
void villagers_keep_lanterns(Villagers *all, const VillagersAround *around, bool jumped);
#endif
