/* villager_plan: what is to be done at which hour, for each kind of people, and what they make of
 * rain. By the clock and by who they are, never by chance. */
#ifndef VILLAGER_PLAN_H
#define VILLAGER_PLAN_H
#include "villagers.h"

typedef struct {
    float from_h;
    VillagerDuty duty;
    VillagerTool tool;
} DayPart;

const DayPart *villager_plan_at(const Villagers *all, const Villager *v,
                                const VillagersAround *around);
/* in a cape of straw: some work cannot wait */
bool villager_works_in_rain(const Villager *v);
/* under the nearest roof, instead of running home */
bool villager_waits_in_rain(const Villager *v);
/* 0..1, his own for good, another for each salt */
float villager_any(const Villager *v, int32_t salt);
#endif
