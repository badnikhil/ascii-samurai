#include "villager_bell.h"

#include <math.h>

#include "clock.h"
#include "villager_day.h"
#include "villager_load.h"
#include "villager_plan.h"
#include "villager_steer.h"

#define HEARS_M 80.0f
#define NOTICES_LEAST_S 0.25f /* before he stops, his own */
#define NOTICES_SPREAD_S 0.5f
#define HEEDS_S 6.0f
#define TURNS_S 1.5f /* until he bows */
#define BOWS_SHARE 0.6f
#define RINGS_FROM_H 23.0 /* he has to walk there */
#define RINGS_TO_H 5.5
#define HANDS_APART_M 0.10f
#define WRIST_BACK_M 0.07f
#define ANY_NOTICES 31 /* of villager_any */
#define ANY_BOWS 32

static float notices_s(const Villager *v) {
    return NOTICES_LEAST_S + NOTICES_SPREAD_S * villager_any(v, ANY_NOTICES);
}

void villagers_hear_bell(Villagers *all, Vec3 at, float was_m, float far_m, bool is_night,
                         int32_t ringer) {
    for (int32_t i = 0; i < all->count; i++) {
        Villager *v = &all->all[i];
        const float off_m = villager_way_to(v, at).m;
        const bool goes_through = v->day.stage == DAY_IN || v->day.stage == DAY_OUT;
        if (i == ringer || v->sleeps || villager_is_in(v) || goes_through || off_m < was_m ||
            off_m >= far_m || off_m > HEARS_M || v->watches > 0) {
            continue; /* v->watches: the fireworks come first */
        }
        const bool is_old = v->kind == VILLAGER_ELDER || v->kind == VILLAGER_GRANDMOTHER;
        const bool bows = is_night && (is_old || villager_any(v, ANY_BOWS) < BOWS_SHARE);
        v->hears = (VillagerHears){ HEEDS_S + notices_s(v), bows, at };
    }
}

void villager_mind_bell(Villager *v, float dt_s) {
    VillagerHears *hears = &v->hears;
    if (hears->heeds_s <= 0) {
        return;
    }
    hears->heeds_s -= dt_s;
    if (hears->heeds_s > HEEDS_S || v->does >= VILLAGER_BACKS_OFF) {
        return; /* he has not noticed yet, or has other cares */
    }
    v->does = VILLAGER_STANDS;
    v->left_s = fmaxf(v->left_s, hears->heeds_s);
    if (hears->bows && hears->heeds_s < HEEDS_S - TURNS_S) {
        hears->bows = false;
        hero_bow_begin(&v->bow);
    }
}

float villager_to_bell_rad(const Villager *v) {
    const Vec2 to = villager_way_to(v, v->hears.at).to;
    return atan2f(to.y, to.x);
}

bool villager_is_ringer(const Villagers *all, const Villager *v) {
    int32_t first = 0;
    while (first < all->count && all->all[first].kind != VILLAGER_BROAD) {
        first++;
    }
    return v == &all->all[first];
}

bool villager_rings_now(double calendar_day) {
    const double year = calendar_day / CLOCK_DAYS_PER_YEAR;
    const double day = (year - floor(year)) * CLOCK_DAYS_PER_YEAR;
    return day >= CLOCK_DAYS_PER_YEAR - 1 + RINGS_FROM_H / CLOCK_HOURS_PER_DAY ||
           day < RINGS_TO_H / CLOCK_HOURS_PER_DAY;
}

void villager_hold_rope(Villager *v, Vec3 rope, float grips, float bell_rad) {
    const Vec3 fingers = { cosf(bell_rad), sinf(bell_rad), 0 };
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        const float up_m = side == SIDE_LEFT ? HANDS_APART_M : 0;
        Vec3 wrist = vec3_sub(rope, vec3_scale(fingers, WRIST_BACK_M));
        wrist.z += up_m;
        const Vec3 is = v->gait.body.joint[joint_of(JOINT_WRIST, side)];
        villager_arm_to(v, side, vec3_lerp(is, wrist, smoothf(0, 1, grips)), fingers);
    }
}
