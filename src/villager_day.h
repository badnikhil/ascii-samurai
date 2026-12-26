/* villager_day: the day of somebody who lives in the village. The hour says what is to be done and
 * with what in the hands: out of the house in the morning, water, the yard, the vegetables, a rest,
 * home in the evening; under a roof while it rains. Only indoors do they change what they carry.
 * What they do follows from the clock and the weather, so whoever slept or saw the clock jump is
 * simply put where the hour has him. */
#ifndef VILLAGER_DAY_H
#define VILLAGER_DAY_H
#include "villagers.h"

/* he lives in that house (Village.houses) from now on, and is where the hour has him */
void villager_day_begin(Villagers *all, Villager *v, int32_t house, const VillagersAround *around);
/* where he is and what he does at this hour, at once */
void villager_day_place(const Villagers *all, Villager *v, const VillagersAround *around);
/* what he does next: sets `does` and the stage. After it: */
void villager_day_decide(Villagers *all, Villager *v, const VillagersAround *around);
/* once a step, before them all; jumped: the clock did */
void villagers_keep_lanterns(Villagers *all, const VillagersAround *around, bool jumped);
/* the way he wants to go now, m/s for a pace of 1 at the most */
Vec2 villager_day_way(const Villager *v, const VillagersAround *around);
/* where he turns to when he does not walk; false: nowhere in particular */
bool villager_day_heading(const Villager *v, const VillagersAround *around, float *out_rad);
/* between the door and the room, where the walls of the village do not count; moves him then */
bool villager_day_through_door(Villager *v, const VillagersAround *around);

static inline bool villager_is_in(const Villager *v) {
    return v->day.stage == DAY_INSIDE;
}
static inline bool villager_is_seated(const Villager *v) {
    return v->day.sit > 0;
}
#endif
