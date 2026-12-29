#include "villager_plan.h"

#include <math.h>

#include "hash.h"
#include "villager_bell.h"
#include "villager_lanterns.h"

#define HOURS 24.0f
#define EARLY_H 0.7f /* from the first to the last of them, at every change of the day */
#define SALT 0x64617973u
#define PARTS 7
#define NOBODYS_HOME 1000 /* more than there are spots */

/* By what a village did in summer: out at first light, to the plots while it is cool, the heat of
 * noon in the shade, in at dusk. At every hour of the day somebody is at the well and on the
 * square. */
static const DayPart DAYS[VILLAGER_KINDS][PARTS] = {
    [VILLAGER_ELDER] = { { 0, DUTY_HOME, TOOL_NONE },
                         { 6.1f, DUTY_SWEEP, TOOL_BROOM },
                         { 11.2f, DUTY_REST, TOOL_STICK },
                         { 12.4f, DUTY_HOME, TOOL_NONE },
                         { 13.8f, DUTY_REST, TOOL_STICK },
                         { 15.4f, DUTY_SWEEP, TOOL_BROOM },
                         { 18.9f, DUTY_HOME, TOOL_NONE } },
    [VILLAGER_WOMAN] = { { 0, DUTY_HOME, TOOL_NONE },
                         { 5.9f, DUTY_TEND, TOOL_PACK },
                         { 8.6f, DUTY_TALK, TOOL_PACK },
                         { 12.0f, DUTY_HOME, TOOL_NONE },
                         { 12.9f, DUTY_TEND, TOOL_PACK },
                         { 16.2f, DUTY_TALK, TOOL_PACK },
                         { 19.0f, DUTY_HOME, TOOL_NONE } },
    [VILLAGER_FARMER] = { { 0, DUTY_HOME, TOOL_NONE },
                          { 5.8f, DUTY_TEND, TOOL_NONE },
                          { 8.4f, DUTY_WATER, TOOL_POLE },
                          { 12.2f, DUTY_REST, TOOL_NONE },
                          { 13.6f, DUTY_TEND, TOOL_NONE },
                          { 15.8f, DUTY_WATER, TOOL_POLE },
                          { 19.3f, DUTY_HOME, TOOL_NONE } },
    [VILLAGER_GRANDMOTHER] = { { 0, DUTY_HOME, TOOL_NONE },
                               { 7.0f, DUTY_REST, TOOL_STICK },
                               { 8.8f, DUTY_TALK, TOOL_STICK },
                               { 12.1f, DUTY_HOME, TOOL_NONE },
                               { 13.8f, DUTY_TALK, TOOL_STICK },
                               { 18.2f, DUTY_HOME, TOOL_NONE },
                               { 24, DUTY_HOME, TOOL_NONE } },
    [VILLAGER_BROAD] = { { 0, DUTY_HOME, TOOL_NONE },
                         { 5.9f, DUTY_WATER, TOOL_POLE },
                         { 12.4f, DUTY_REST, TOOL_NONE },
                         { 13.7f, DUTY_WATER, TOOL_POLE },
                         { 16.0f, DUTY_TEND, TOOL_NONE },
                         { 17.4f, DUTY_WATER, TOOL_POLE },
                         { 19.4f, DUTY_HOME, TOOL_NONE } },
    [VILLAGER_CHILD] = { { 0, DUTY_HOME, TOOL_NONE },
                         { 7.2f, DUTY_PLAY, TOOL_NONE },
                         { 12.0f, DUTY_HOME, TOOL_NONE },
                         { 12.8f, DUTY_PLAY, TOOL_NONE },
                         { 19.1f, DUTY_HOME, TOOL_NONE },
                         { 24, DUTY_HOME, TOOL_NONE },
                         { 24, DUTY_HOME, TOOL_NONE } },
};
static const DayPart LIGHTING = { 0, DUTY_LAMPS, TOOL_TAPER };
static const DayPart RINGING = { 0, DUTY_BELL, TOOL_NONE };
static const DayPart WATCHING = { 0, DUTY_WATCH, TOOL_NONE };
static const DayPart PUTTING_OUT = { 0, DUTY_LAMPS, TOOL_SNUFFER };

const DayPart *villager_plan_at(const Villagers *all, const Villager *v,
                                const VillagersAround *around) {
    if (v->day.lights && villager_lanterns_wait(all, around)) {
        return villager_is_evening(around) ? &LIGHTING : &PUTTING_OUT;
    }
    if (villager_is_ringer(all, v) && villager_rings_now(around->calendar_day)) {
        return &RINGING;
    }
    if (around->festival.is_on) {
        return &WATCHING;
    }
    const double day = around->calendar_day;
    const float hour =
        (float)((day - floor(day)) * (double)HOURS) + EARLY_H * (villager_any(v, 0) - 0.5f);
    const DayPart *part = DAYS[v->kind];
    while (part + 1 < DAYS[v->kind] + PARTS && part[1].from_h <= hour) {
        part++;
    }
    return part;
}

bool villager_works_in_rain(const Villager *v) {
    return (v->kind == VILLAGER_FARMER || v->kind == VILLAGER_BROAD) && villager_any(v, 7) < 0.6f;
}

bool villager_waits_in_rain(const Villager *v) {
    return villager_any(v, 5) < 0.55f;
}

float villager_any(const Villager *v, int32_t salt) {
    const bool lives_here = v->day.stage != DAY_NONE;
    return hash_unit(lives_here ? v->day.home : NOBODYS_HOME + v->id, salt, SALT);
}
