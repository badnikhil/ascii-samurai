/* villager_fire: what somebody of the village does when something burns loose near him: he
 * flinches with his arms before his face, runs until he is far enough, looking back over his
 * shoulder, turns round and watches from foot to foot until it is out: some point at it, all hold a
 * hand up against the heat now and then, and step back when it flares. */
#ifndef VILLAGER_FIRE_H
#define VILLAGER_FIRE_H
#include "villagers.h"

/* sets `does`; after he has minded her */
void villager_mind_fire(Villager *v, const VillagersAround *around);
/* something flies by there, or strikes: he ducks, then stares at the place */
void villager_startle(Villager *v, Vec3 at);
/* over the ground, before he makes room for others */
Vec2 villager_from_fire(const Villager *v);
bool villager_looks_back(const Villager *v);
/* how his trunk shrinks back, and leans into his run; before his gait's step */
void villager_fire_stance(const Villager *v, HeroStance *stance);
void villager_fire_arms(Villager *v); /* after villager_load_step */
#endif
