/* villager_steer: where a villager's feet want to go: along his path, to the left past whoever comes
 * towards him, and never too near to anybody. */
#ifndef VILLAGER_STEER_H
#define VILLAGER_STEER_H
#include "villagers.h"

#define BACK_MPS 0.9f /* backwards, and out of the way */

typedef struct {
    Vec2 to; /* a unit vector */
    float m;
} VillagerWay;
VillagerWay villager_way_to(const Villager *v, Vec3 to);

Vec2 villager_along_path(Villager *v, float pace);
void villager_next_point(Villager *v);
int32_t villager_nearest_point(const VillagerPath *path, Vec2 at_m);
/* `vel`, with room for the others and for her, if she is there */
Vec2 villager_with_room(const Villagers *all, const Villager *v, const HerSigns *her, Vec2 vel);
/* `vel`, towards her no faster than his feet can still stop: nobody pushes her about, not even one
 * who runs from fire */
Vec2 villager_not_into_her(const Villager *v, const HerSigns *her, Vec2 vel);
#endif
