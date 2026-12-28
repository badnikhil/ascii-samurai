#include "villager_fire.h"

#include "villager_load.h"
#include "villager_people.h"
#include "villager_plan.h"
#include "villager_steer.h"

#define NOTICES_M 14.0f
#define MINDS_M 17.0f
#define SAFE_M 9.0f
#define HELPER_NOTICES_M 1.2f /* who throws water goes nearer */
#define HELPER_SAFE_M 2.0f
#define SAFE_SPREAD_M 2.0f /* from one to the next */
#define STOPS_LATER_M 0.7f /* one who runs goes so much farther */
#define STARTLES_LEAST_S 0.35f
#define STARTLES_SPREAD_S 0.25f
#define NOTICES_LATER_S 0.4f /* from the first to the last of them */
#define CALMS_S 3.0f
#define LOOKS_EVERY 6  /* PERF: steps */
#define STEP_M 1.4f    /* so far he looks whether the way is free */
#define BODY_M 0.25f
#define KNEE_M 0.5f
#define RUNS_LEAST_MPS 1.6f /* the old hobble as fast as they can */
#define FEAR_HURRIES 1.2f   /* of the pace they run at on other days */
#define SIDEWAYS_SHARE 0.35f /* of it, until he has turned to where he runs */
#define RUNS_LEAN 0.16f     /* tangent, forward */
#define LOOKS_BACK_AFTER_S 0.5f /* over his shoulder, and again every */
#define LOOKS_BACK_EVERY_S 2.1f
#define LOOKS_BACK_FOR_S 0.8f
#define LOOKS_BACK_SPREAD_S 0.7f /* from one to the next */
#define FLINCHES_MPS 1.1f   /* back from it */

/* watching: now and then his weight goes over to the other foot, and some point */
#define SHIFTS_EVERY_S 1.7f
#define SHIFTS_FOR_S 0.45f
#define SHIFTS_MPS 0.28f
#define POINT_SHARE 0.4f
#define POINTS_AFTER_S 0.5f
#define POINTS_FOR_S 3.0f
#define WARDS_EVERY_S 4.6f /* a hand between the heat and his face */
#define WARDS_FOR_S 2.4f
#define WARDS_IN_S 0.4f

/* It flares: a quarter more of the grass burns than he had got used to. */
#define FLARES_BY 1.25f
#define FLARES_CELLS 2.0f
#define USED_TO_IT 0.06f /* a share of the gap, each time he looks */
#define FLARES_FOR_S 0.55f
#define FLARES_LATER_S 0.4f /* from the first to the last who steps back */
#define STEPS_BACK_MPS 0.9f

/* his arms and his trunk */
#define RAISES_S 0.13f
#define LOWERS_S 0.45f
#define POINTS_IN_S 0.35f
#define BEFORE_FACE_M 0.27f
#define HANDS_APART_M 0.10f
#define RECOILS_RAD 0.20f
#define LEANS_AWAY_RAD 0.12f /* as he steps back */
#define WARD_AHEAD_M 0.24f
#define WARD_UP_M 0.08f
#define CROUCHES_M 0.07f
#define DUCKS_M 0.24f /* from an arrow */
#define DUCKS_S 0.7f

static void look_for_fire(Villager *v, const VillagersAround *around);
static Vec2 free_way(const Villager *v, const VillagersAround *around, Vec2 off);
static float startle_long_s(const Villager *v);
static bool flinches(const Villager *v);
static bool wants_to_ward(const Villager *v);
static bool steps_back(const VillagerFright *fright);
static float towards(float from, float to, float step);

void villager_mind_fire(Villager *v, const VillagersAround *around) {
    VillagerFright *fright = &v->fright;
    const float dt_s = around->dt_s;
    const bool is_in_door = v->day.stage == DAY_IN || v->day.stage == DAY_OUT;
    const bool minded = fright->minds_s > 0;
    if (!around->flames.grass || v->does == VILLAGER_STUMBLES || is_in_door ||
        (!minded && fright->shields <= 0 && fright->wards <= 0 && !flames_any(&around->flames))) {
        return;
    }
    if (++fright->steps % LOOKS_EVERY == 0) {
        look_for_fire(v, around);
    }
    if (fright->sees && !minded) {
        fright->startles_s = startle_long_s(v) + NOTICES_LATER_S * villager_any(v, 19);
        fright->watches_s = 0;
    }
    fright->startles_s = fmaxf(fright->startles_s - dt_s, 0);
    /* who has water to fetch does not stand and stare */
    fright->minds_s = v->pail.helps && !fright->runs ? 0
                      : fright->sees                 ? CALMS_S
                                                     : fmaxf(fright->minds_s - dt_s, 0);
    const bool is_off = fright->runs && fright->startles_s <= 0;
    fright->runs_s = is_off ? fright->runs_s + dt_s : 0;
    const bool watches = fright->minds_s > 0 && fright->startles_s <= 0 && !fright->runs;
    fright->watches_s = watches ? fright->watches_s + dt_s : 0;
    const bool points = villager_any(v, 13) < POINT_SHARE && fright->watches_s > POINTS_AFTER_S &&
                        fright->watches_s < POINTS_AFTER_S + POINTS_FOR_S;
    fright->points = towards(fright->points, points, dt_s / POINTS_IN_S);
    fright->flares_s = fmaxf(fright->flares_s - dt_s, 0);
    fright->wards = towards(fright->wards, wants_to_ward(v), dt_s / WARDS_IN_S);
    const bool shields = flinches(v);
    fright->ducks = fright->ducks && fright->minds_s > 0;
    fright->shields = towards(fright->shields, shields, dt_s / (shields ? RAISES_S : LOWERS_S));
    if (fright->minds_s > 0) {
        v->does = VILLAGER_FEARS_FIRE;
    } else if (v->does == VILLAGER_FEARS_FIRE) {
        v->does = VILLAGER_STANDS;
        v->left_s = 2;
    }
}

void villager_startle(Villager *v, Vec3 at) {
    VillagerFright *fright = &v->fright;
    if (fright->minds_s <= 0) {
        fright->startles_s = DUCKS_S;
        fright->watches_s = 0;
        fright->ducks = true;
    }
    fright->minds_s = CALMS_S + DUCKS_S;
    fright->fire_m = (Vec2){ at.x, at.y };
    v->does = VILLAGER_FEARS_FIRE;
}

static void look_for_fire(Villager *v, const VillagersAround *around) {
    VillagerFright *fright = &v->fright;
    const Vec2 at = { v->body.pos.x, v->body.pos.y };
    const bool helps = v->pail.helps;
    const float minds_m = helps ? HELPER_SAFE_M : MINDS_M;
    const float notices_m = helps ? HELPER_NOTICES_M : NOTICES_M;
    const Vec2 off =
        flames_way_off(&around->flames, at, fright->minds_s > 0 ? minds_m : notices_m);
    const float far_m = vec2_len(off);
    const float safe_m = helps ? HELPER_SAFE_M : SAFE_M + SAFE_SPREAD_M * villager_any(v, 11);
    fright->sees = far_m > 0;
    fright->runs = fright->sees && far_m < safe_m + (fright->runs ? STOPS_LATER_M : 0);
    fright->way = fright->runs ? free_way(v, around, off) : (Vec2){ 0, 0 };
    if (fright->sees) {
        fright->fire_m = vec2_sub(at, off);
    }
    const float cells = (float)around->flames.grass->burning;
    if (cells > FLARES_BY * fright->calm_cells + FLARES_CELLS) {
        fright->flares_s = FLARES_FOR_S + FLARES_LATER_S * villager_any(v, 15);
        fright->calm_cells = cells;
    }
    fright->calm_cells += (cells - fright->calm_cells) * USED_TO_IT;
}

static float startle_long_s(const Villager *v) {
    return STARTLES_LEAST_S + STARTLES_SPREAD_S * villager_any(v, 12);
}

/* until then he has not taken in what he sees */
static bool flinches(const Villager *v) {
    const float left_s = v->fright.startles_s;
    return left_s > 0 && (v->fright.ducks || left_s <= startle_long_s(v));
}

static bool wants_to_ward(const Villager *v) {
    const VillagerFright *fright = &v->fright;
    const float turn = fright->watches_s / WARDS_EVERY_S + villager_any(v, 16);
    const bool in_turn = (turn - floorf(turn)) * WARDS_EVERY_S < WARDS_FOR_S;
    return fright->watches_s > 0 && fright->points <= 0 && (in_turn || fright->flares_s > 0);
}

static bool steps_back(const VillagerFright *fright) {
    return fright->watches_s > 0 && fright->flares_s > 0 && fright->flares_s < FLARES_FOR_S;
}

static float towards(float from, float to, float step) {
    return from + clampf(to - from, -step, step);
}

Vec2 villager_from_fire(const Villager *v) {
    const VillagerFright *fright = &v->fright;
    if (v->day.sit > 0) { /* first he gets up */
        return (Vec2){ 0, 0 };
    }
    const Vec2 at = { v->body.pos.x, v->body.pos.y };
    const Vec2 off = vec2_norm(vec2_sub(at, fright->fire_m));
    if (fright->startles_s > 0) {
        return vec2_scale(off, flinches(v) ? FLINCHES_MPS : 0);
    }
    if (fright->runs) {
        const float mps = fmaxf(FEAR_HURRIES * VILLAGER_PEOPLE[v->kind].run_mps, RUNS_LEAST_MPS);
        const float ahead = fright->way.x * cosf(v->heading_rad) +
                            fright->way.y * sinf(v->heading_rad);
        return vec2_scale(fright->way, mps * lerpf(SIDEWAYS_SHARE, 1, fmaxf(ahead, 0)));
    }
    if (steps_back(fright)) {
        return vec2_scale(off, STEPS_BACK_MPS);
    }
    const float turns = fright->watches_s / SHIFTS_EVERY_S + villager_any(v, 14);
    const bool shifts = (turns - floorf(turns)) * SHIFTS_EVERY_S < SHIFTS_FOR_S;
    const float side = (int32_t)turns & 1 ? 1 : -1;
    return shifts ? (Vec2){ -off.y * side * SHIFTS_MPS, off.x * side * SHIFTS_MPS }
                  : (Vec2){ 0, 0 };
}

void villager_fire_stance(const Villager *v, HeroStance *stance) {
    const float leans_away = sinf(PI_F * fminf(v->fright.flares_s / FLARES_FOR_S, 1));
    stance->bow_rad -= RECOILS_RAD * v->fright.shields;
    stance->bow_rad -= steps_back(&v->fright) ? LEANS_AWAY_RAD * leans_away : 0;
    stance->sink_m += (v->fright.ducks ? DUCKS_M : CROUCHES_M) * v->fright.shields;
    if (v->fright.runs) {
        stance->lean += RUNS_LEAN * v->gait.run;
    }
}

bool villager_looks_back(const Villager *v) {
    const float after_s = LOOKS_BACK_AFTER_S + LOOKS_BACK_SPREAD_S * villager_any(v, 17);
    const float since_s = v->fright.runs_s - after_s;
    return since_s > 0 && fmodf(since_s, LOOKS_BACK_EVERY_S) < LOOKS_BACK_FOR_S;
}

/* The left one is free whatever he carries, but for a broom. */
void villager_fire_arms(Villager *v) {
    const VillagerFright *fright = &v->fright;
    const Skeleton *body = &v->gait.body;
    const Vec3 to_fire = vec3_norm((Vec3){ fright->fire_m.x - v->body.pos.x,
                                           fright->fire_m.y - v->body.pos.y, 0 });
    const Vec3 left = { -to_fire.y, to_fire.x, 0 };
    const bool is_right_free = v->tool == TOOL_NONE || v->tool == TOOL_PACK;
    for (int32_t side = 0; side < SIDE_COUNT && fright->shields > 0; side++) {
        if (side == SIDE_RIGHT && !is_right_free) {
            continue;
        }
        const Vec3 aside = vec3_scale(left, HANDS_APART_M * side_sign(side));
        const Vec3 before = vec3_add(body->joint[JOINT_HEAD], vec3_scale(to_fire, BEFORE_FACE_M));
        const Vec3 wrist = body->joint[joint_of(JOINT_WRIST, side)];
        villager_arm_to(v, side, vec3_lerp(wrist, vec3_add(before, aside), fright->shields),
                        vec3_add(vec3_scale(left, -side_sign(side)), (Vec3){ 0, 0, 0.6f }));
    }
    if (fright->wards > 0) {
        const int32_t side = is_right_free && villager_any(v, 18) < 0.5f ? SIDE_RIGHT : SIDE_LEFT;
        const Vec3 inwards = vec3_scale(left, -side_sign(side));
        const Vec3 wrist = body->joint[joint_of(JOINT_WRIST, side)];
        Vec3 before = vec3_add(body->joint[JOINT_HEAD], vec3_scale(to_fire, WARD_AHEAD_M));
        before = vec3_sub(before, vec3_scale(inwards, 0.5f * HANDS_APART_M));
        before.z += WARD_UP_M;
        const float share = fright->wards * fright->wards * (3 - 2 * fright->wards);
        villager_arm_to(v, side, vec3_lerp(wrist, before, share),
                        vec3_add(vec3_scale(inwards, 0.6f), (Vec3){ 0, 0, 0.8f }));
    }
    if (fright->points > 0) {
        const Vec3 shoulder = body->joint[joint_of(JOINT_SHOULDER, SIDE_LEFT)];
        const Vec3 wrist = body->joint[joint_of(JOINT_WRIST, SIDE_LEFT)];
        const float share = fright->points * fright->points * (3 - 2 * fright->points);
        villager_arm_to(v, SIDE_LEFT, vec3_lerp(wrist, vec3_add(shoulder, to_fire), share),
                        to_fire);
    }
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
