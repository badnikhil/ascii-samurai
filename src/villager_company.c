#include "villager_company.h"

#include <math.h>

#include "villager_steer.h"

#define NODS_WITHIN_M 2.8f
#define NOD_S 1.1f
#define NOD_RAD 0.24f
#define NODS_AGAIN_S 30.0f
#define FACES 0.35f    /* the cosine: he has him before him */
#define SPEAKS_S 3.4f  /* then it is the other's turn */

static int32_t other_to_talk_to(const Villagers *all, const Villager *v,
                                const VillagersAround *around);
static int32_t other_to_greet(const Villagers *all, const Villager *v);
static bool has_before_him(const Villager *v, const Villager *other);

void villager_company_step(const Villagers *all, Villager *v, const VillagersAround *around) {
    v->nod_s = fmaxf(v->nod_s - around->dt_s, 0);
    v->nodded_s = fmaxf(v->nodded_s - around->dt_s, 0);
    v->day.speaks = 0;
    if ((v->day.stage != DAY_WAY && v->day.stage != DAY_THERE) || v->does >= VILLAGER_BACKS_OFF ||
        v->answer_s >= 0 || v->bow.depth > 0) {
        v->looks_at = 0;
        v->nod_s = 0;
        return;
    }
    const int32_t talks_to = other_to_talk_to(all, v, around);
    if (talks_to > 0) {
        const VillageSpot *spot = &around->ways->spot[v->day.spot];
        const double turns = around->now_s / (double)SPEAKS_S;
        const bool is_first = spot->at_m.x > spot->in_m.x;
        const float part = (float)(turns - floor(turns));
        if (((int64_t)floor(turns) & 1) == (int64_t)is_first) {
            v->day.speaks = fminf(2.2f * sinf(PI_F * part), 1);
        } else if (v->nod_s <= 0 && part > 0.6f) { /* he agrees */
            v->nod_s = 0.5f * NOD_S;
        }
        v->looks_at = talks_to;
        return;
    }
    const int32_t passes = v->nodded_s <= 0 ? other_to_greet(all, v) : 0;
    if (passes > 0) {
        v->looks_at = passes;
        v->nod_s = NOD_S;
        v->nodded_s = NODS_AGAIN_S;
    } else if (v->nod_s <= 0) {
        v->looks_at = 0;
    }
}

float villager_nod_rad(const Villager *v) {
    const float part = sinf(PI_F * clampf(v->nod_s / NOD_S, 0, 1));
    return NOD_RAD * part * part;
}

/* who stands at the other place of his pair */
static int32_t other_to_talk_to(const Villagers *all, const Villager *v,
                                const VillagersAround *around) {
    const VillageSpot *spot = &around->ways->spot[v->day.spot];
    if (v->day.stage != DAY_THERE || spot->kind != SPOT_TALK || v->day.duty != DUTY_TALK) {
        return 0;
    }
    for (int32_t i = 0; i < all->count; i++) {
        const Villager *other = &all->all[i];
        const VillageSpot *his = &around->ways->spot[other->day.spot];
        if (other != v && other->day.stage == DAY_THERE && his->kind == SPOT_TALK &&
            his->of == spot->of) {
            return i + 1;
        }
    }
    return 0;
}

static int32_t other_to_greet(const Villagers *all, const Villager *v) {
    for (int32_t i = 0; i < all->count; i++) {
        const Villager *other = &all->all[i];
        const bool is_about =
            !other->sleeps && (other->day.stage == DAY_WAY || other->day.stage == DAY_THERE);
        const bool one_goes = v->day.stage == DAY_WAY || other->day.stage == DAY_WAY;
        if (other != v && is_about && one_goes && has_before_him(v, other) &&
            has_before_him(other, v)) {
            return i + 1;
        }
    }
    return 0;
}

static bool has_before_him(const Villager *v, const Villager *other) {
    const VillagerWay way = villager_way_to(v, other->body.pos);
    return way.m < NODS_WITHIN_M &&
           way.to.x * cosf(v->heading_rad) + way.to.y * sinf(v->heading_rad) > FACES;
}
