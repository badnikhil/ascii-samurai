/* villager_bell: what the people of the village make of the temple bell: whoever hears it stands
 * still and turns to it, at night some bow; and on the last night of the year one of them strikes
 * it. */
#ifndef VILLAGER_BELL_H
#define VILLAGER_BELL_H
#include "villagers.h"

/* The sound gets to `far_m` round the bell in this step, and was at `was_m` in the last one. All
 * but `ringer`, his number or -1, who hears it from under the roof. */
void villagers_hear_bell(Villagers *all, Vec3 at, float was_m, float far_m, bool is_night,
                         int32_t ringer);
void villager_mind_bell(Villager *v, float dt_s); /* after he has minded her */
float villager_to_bell_rad(const Villager *v);
/* the first of the broad men; the others watch the fireworks */
bool villager_is_ringer(const Villagers *all, const Villager *v);
/* he is on his way to it or at it: from an hour before midnight on the last day of the year until
 * dawn */
bool villager_rings_now(double calendar_day);
/* both hands on the rope there; grips: 0..1; bell_rad: the way to the bell. After his pose. */
void villager_hold_rope(Villager *v, Vec3 rope, float grips, float bell_rad);
#endif
