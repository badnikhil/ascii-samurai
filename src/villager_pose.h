/* villager_pose: how a villager's body carries out what he decided: his trunk, his steps and his
 * arms, by the walk and run of real people (FOLK_MANNER), and each a little in his own way.
 * villagers_pose is in villagers.h. */
#ifndef VILLAGER_POSE_H
#define VILLAGER_POSE_H
#include "villagers.h"

/* as he stands there, everything at rest */
void villager_pose_at_once(Villager *v, const VillagersAround *around);
#endif
