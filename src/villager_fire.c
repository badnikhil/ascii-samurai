#include "villager_fire.h"

#include "villager_people.h"
#include "villager_plan.h"
#include "villager_steer.h"

#define NOTICES_M 10.0f
#define MINDS_M 13.0f
#define RUNS_WITHIN_M 3.8f
#define WALKS_FROM_M 5.5f /* running so far */
#define SAFE_M 6.5f
#define SAFE_SPREAD_M 2.0f /* from one to the next */
#define TAKES_IN_LEAST_S 0.3f
#define TAKES_IN_SPREAD_S 0.7f
#define CALMS_S 3.0f
#define LOOKS_EVERY 10 /* PERF: steps */
#define STEP_M 1.4f    /* so far he looks whether the way is free */
#define BODY_M 0.25f
#define KNEE_M 0.5f
#define LADEN_RUNS 1.4f /* times his pace, with a pole on the shoulder */

static Vec2 free_way(const Villager *v, const VillagersAround *around, Vec2 off);

void villager_mind_fire(Villager *v, const VillagersAround *around) {
    VillagerFright *fright = &v->fright;
    const bool is_in_door = v->day.stage == DAY_IN || v->day.stage == DAY_OUT;
    const bool was_afraid = v->does == VILLAGER_FEARS_FIRE;
    if (!around->flames.grass || v->does == VILLAGER_STUMBLES || is_in_door) {
        return;
    }
    if (!flames_any(&around->flames) && fright->minds_s <= 0) {
        return;
    }
    if (++fright->steps % LOOKS_EVERY == 0) {
        const Vec2 at = { v->body.pos.x, v->body.pos.y };
        const Vec2 off =
            flames_way_off(&around->flames, at, fright->minds_s > 0 ? MINDS_M : NOTICES_M);
        const float far_m = vec2_len(off);
        const float safe_m = SAFE_M + SAFE_SPREAD_M * villager_any(v, 11);
        fright->sees = far_m > 0;
        if (fright->sees) {
            fright->runs = far_m < (fright->runs ? WALKS_FROM_M : RUNS_WITHIN_M);
            fright->fire_m = vec2_sub(at, off);
            fright->way = far_m < safe_m ? free_way(v, around, off) : (Vec2){ 0, 0 };
        } else {
            fright->way = (Vec2){ 0, 0 };
        }
    }
    if (fright->sees && fright->minds_s <= 0) {
        fright->takes_in_s = TAKES_IN_LEAST_S + TAKES_IN_SPREAD_S * villager_any(v, 12);
    }
    fright->takes_in_s -= around->dt_s;
    fright->minds_s = fright->sees ? CALMS_S : fright->minds_s - around->dt_s;
    if (fright->minds_s > 0) {
        v->does = VILLAGER_FEARS_FIRE;
    } else if (was_afraid) {
        v->does = VILLAGER_STANDS;
        v->left_s = 2;
    }
}

Vec2 villager_from_fire(const Villager *v) {
    const VillagerPerson *who = &VILLAGER_PEOPLE[v->kind];
    const float runs_mps = v->tool == TOOL_POLE ? LADEN_RUNS * who->pace_mps : who->run_mps;
    const bool stands = v->fright.takes_in_s > 0 || v->day.sit > 0;
    return vec2_scale(v->fright.way, stands ? 0 : v->fright.runs ? runs_mps : BACK_MPS);
}

/* the way that leads farthest from it and that nothing bars; 0: there is none */
static Vec2 free_way(const Villager *v, const VillagersAround *around, Vec2 off) {
    enum { WAYS = 12 };
    const Vec3 from = { v->body.pos.x, v->body.pos.y, v->body.pos.z + KNEE_M };
    const Vec2 at = { from.x, from.y };
    Vec2 best = { 0, 0 };
    float best_m = vec2_len(off);
    for (int32_t i = 0; i < WAYS; i++) {
        const Vec2 way = vec2_rot(vec2_norm(off), TAU_F * (float)i / WAYS);
        const Vec2 by = vec2_scale(way, STEP_M);
        const ShapePath path = { from, { by.x, by.y, 0 }, BODY_M };
        const float gets_m = vec2_len(vec2_add(off, by));
        ColliderHit hit;
        if (gets_m > best_m && !colliders_sweep(around->ground.colliders, &path, 0, &hit) &&
            !grass_fire_bars(around->flames.grass, at, vec2_add(at, by))) {
            best_m = gets_m;
            best = way;
        }
    }
    return best;
}
