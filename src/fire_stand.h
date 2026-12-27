/* fire_stand: what a fire burns on when it is not on the ground: a pole with an iron basket or an
 * iron bowl on three legs, for the 3D picture. */
#ifndef FIRE_STAND_H
#define FIRE_STAND_H
#include "set_build.h"

/* at: the embers; up_m: so high over its foot */
void fire_stand_add(LookSet *set, Vec3 at, float wide_m, float up_m);
/* a round stick; half_m: its thickness at both ends */
void fire_stand_rod(LookSet *set, Vec3 from, Vec3 to, Vec2 half_m, const SetWeave *weave);
#endif
