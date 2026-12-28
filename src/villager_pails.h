/* villager_pails: the people of the village against a fire. Whoever is strong enough and near runs
 * to the well, fills a pail, runs to a roof and throws the water on it, and goes for more. They
 * throw at the edge of the fire that is nearest to them; a roof of which too much burns is given
 * up, and they wet the next one before it catches. None goes near flames, and rain ends it. */
#ifndef VILLAGER_PAILS_H
#define VILLAGER_PAILS_H
#include "villagers.h"

bool villager_can_help(const Villager *v);
/* what he does about a fire in this step: sets `does`; false: nothing, his day goes on. Only out of
 * doors */
bool villager_pails_decide(const Villagers *all, Villager *v, const VillagersAround *around);
/* as villager_day_way and villager_day_heading, while he helps */
Vec2 villager_pails_way(const Villager *v, const VillagersAround *around);
float villager_pails_heading(const Villager *v, const VillagersAround *around);
/* TOOL_PAIL in his hand, after his gait's step; dt_s 0: at rest */
void villager_pail_hold(Villager *v, float dt_s);
float villager_pail_bow_rad(const Villager *v); /* back for the swing, and into it */
#endif
