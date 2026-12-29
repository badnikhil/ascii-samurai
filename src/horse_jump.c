#include "horse.h"
#include "physics_constants.h"

#define LEAST_MPS 4.4f    /* slower it does not jump: a canter */
#define LOOKS_EVERY_M 0.2f
#define HALF_WIDE_M 0.36f /* so far to each side of its middle nothing may stand */
#define STEPS_ON_M 0.12f  /* what is no higher is under its hooves in any stride */
#define THICKEST_M 1.6f   /* what is longer along its way is something to walk on */
#define WIDEST_STREAM_M 2.6f
#define STREAM_FROM_M 0.05f /* deep */
#define OVERHEAD_M 4.2f   /* under a branch or a beam as high as that there is room for her */
#define FOLDS_M 0.42f     /* over the way of its trunk: its hooves, tucked up */
#define OVER_IT_M 0.08f
#define HOOF_ASIDE_M 0.55f /* before and behind the middle of its trunk its folded legs are */
#define LEAST_RISE_M 0.50f /* it gives even a low one room */
#define BANK_M 0.9f       /* it takes off, and lands, so far from the water */
#define GATHERS_S 0.9f    /* two strides */
#define LANDS_S 0.40f
#define RUNS_OUT_M 1.4f   /* past where it lands */
#define LEVEL_WITHIN_M 0.5f
#define OFF_ITS_WAY_RAD 0.35f

HorseArc horse_jump_arc(const HorseHurdle *hurdle, float speed_mps) {
    const float half_m = 0.5f * (hurdle->to_m - hurdle->from_m);
    const float over_edge_s = (half_m + HOOF_ASIDE_M) / speed_mps;
    const float falls_m = 0.5f * GRAVITY_MPS2 * over_edge_s * over_edge_s;
    const float needs_m = hurdle->up_m > 0 ? hurdle->up_m + OVER_IT_M - FOLDS_M + falls_m : 0;
    const float over_water_s = hurdle->up_m > 0 ? 0 : 2 * (half_m + BANK_M) / speed_mps;
    const float up_mps = fmaxf(sqrtf(2 * GRAVITY_MPS2 * fmaxf(needs_m, LEAST_RISE_M)),
                               0.5f * GRAVITY_MPS2 * over_water_s);
    return (HorseArc){ up_mps, 2 * up_mps / GRAVITY_MPS2, 0.5f * up_mps * up_mps / GRAVITY_MPS2 };
}

static float ground_at(const HorseSurroundings *around, Vec2 at) {
    return terrain_height(around->land.terrain, at.x, at.y);
}

/* how high it is barred there: over the ground, 0 where it is free */
static float barred_m(const HorseSurroundings *around, Vec2 at) {
    ColliderId near[8];
    const float ground_m = ground_at(around, at);
    const int32_t count = colliders_query_circle(around->colliders, at, HALF_WIDE_M, near, 8);
    float up_m = 0;
    for (int32_t i = 0; i < count; i++) {
        const Shape *shape = &colliders_get(around->colliders, near[i])->shape;
        if (shape->z0 < ground_m + OVERHEAD_M) {
            up_m = fmaxf(up_m, shape->z1 + (shape->round_ends ? shape->radius_m : 0) - ground_m);
        }
    }
    return up_m > STEPS_ON_M ? up_m : 0;
}

bool horse_find_hurdle(const Horse *horse, const HorseSurroundings *around, Vec2 along,
                       float within_m, HorseHurdle *out) {
    bool found = false, in_water = false;
    for (float far_m = LOOKS_EVERY_M; far_m < within_m || found; far_m += LOOKS_EVERY_M) {
        const Vec2 at = vec2_add(horse_at(horse), vec2_scale(along, far_m));
        const float up_m = barred_m(around, at);
        const bool is_wet = horse_water_over(around, at) > STREAM_FROM_M;
        if (!found && (up_m > 0 || is_wet)) {
            *out = (HorseHurdle){ .from_m = far_m };
            found = true;
            in_water = up_m == 0;
        }
        if (found && !(in_water ? is_wet : up_m > 0)) {
            return true;
        }
        if (found) {
            out->to_m = far_m;
            out->up_m = fmaxf(out->up_m, up_m);
            if (out->to_m - out->from_m > (in_water ? WIDEST_STREAM_M : THICKEST_M)) {
                return !in_water; /* a ford is no hurdle; a bridge or a house is one too long to clear */
            }
        }
    }
    return false;
}

static bool can_be_cleared(const HorseHurdle *hurdle) {
    const float long_m = hurdle->to_m - hurdle->from_m;
    return hurdle->up_m < HORSE_CLEARS_M &&
           long_m < (hurdle->up_m > 0 ? THICKEST_M : WIDEST_STREAM_M);
}

/* level ground without anything on it, and room to stop */
static bool can_land(const HorseSurroundings *around, Vec2 from, Vec2 along, float past_m,
                     float lands_m) {
    for (float far_m = past_m; far_m < lands_m + RUNS_OUT_M; far_m += LOOKS_EVERY_M) {
        if (barred_m(around, vec2_add(from, vec2_scale(along, far_m))) > 0) {
            return false;
        }
    }
    const Vec2 there = vec2_add(from, vec2_scale(along, lands_m));
    return fabsf(ground_at(around, there) - ground_at(around, from)) < LEVEL_WITHIN_M &&
           horse_water_over(around, there) < HORSE_WADES_FAST_M;
}

/* Looks at what lies ahead, and at the place to leave the ground before it. */
static void look_ahead(Horse *horse, const HorseSurroundings *around, float within_m) {
    HorseJump *jump = &horse->jump;
    const float goes_mps = horse->walker.speed_mps, heading = horse->walker.heading_rad;
    const Vec2 along = { cosf(heading), sinf(heading) };
    HorseHurdle hurdle;
    jump->is_sure = false;
    if (goes_mps < LEAST_MPS || horse->rein.pace <= 1 + (int32_t)HORSE_TROT ||
        fabsf(remainderf(horse->rein.way_rad - heading, TAU_F)) > OFF_ITS_WAY_RAD ||
        !horse_find_hurdle(horse, around, along, within_m, &hurdle) || !can_be_cleared(&hurdle)) {
        return;
    }
    const HorseArc arc = horse_jump_arc(&hurdle, goes_mps);
    const float middle_m = 0.5f * (hurdle.from_m + hurdle.to_m);
    const float half_m = 0.5f * goes_mps * arc.air_s, takes_off_m = middle_m - half_m;
    if (takes_off_m < -goes_mps * around->dt_s ||
        !can_land(around, horse_at(horse), along, hurdle.to_m + LOOKS_EVERY_M, middle_m + half_m)) {
        return;
    }
    jump->is_sure = true;
    jump->takes_off_s = fmaxf(takes_off_m, 0) / goes_mps;
    jump->up_mps = arc.up_mps;
    jump->air_s = arc.air_s;
}

static void change_to(HorseJump *jump, HorseJumpDoes does) {
    jump->does = does;
    jump->since_s = 0;
}

void horse_jump_look(Horse *horse, const HorseSurroundings *around, float within_m) {
    HorseJump *jump = &horse->jump;
    if (horse->mood != HORSE_RIDDEN) {
        *jump = (HorseJump){ 0 };
        return;
    }
    jump->since_s += around->dt_s;
    if (jump->does == HORSE_JUMP_FLIES || !around->colliders) {
        return;
    }
    look_ahead(horse, around, within_m);
    if (jump->is_sure && jump->takes_off_s <= 0.5f * around->dt_s) {
        change_to(jump, HORSE_JUMP_FLIES);
        horse->body.vel = (Vec3){ 0, 0, jump->up_mps };
        horse->body.grounded = false;
    } else if (jump->is_sure && jump->takes_off_s < GATHERS_S) {
        if (jump->does != HORSE_JUMP_GATHERS) {
            change_to(jump, HORSE_JUMP_GATHERS);
        }
    } else if (jump->does == HORSE_JUMP_GATHERS || jump->since_s > LANDS_S) {
        change_to(jump, HORSE_JUMP_NOT);
    }
}

/* a body that is thrown: its speed over the ground stays, its weight does the rest */
void horse_jump_fly(Horse *horse, const HorseSurroundings *around) {
    Entity *body = &horse->body;
    const float dt_s = around->dt_s;
    const Vec2 goes = walker_vel(&horse->walker);
    horse->walker.turn_radps = 0;
    body->prev = body->pos;
    body->vel = (Vec3){ goes.x, goes.y, body->vel.z - GRAVITY_MPS2 * dt_s };
    body->pos.x += goes.x * dt_s;
    body->pos.y += goes.y * dt_s;
    body->pos.z += (body->vel.z + 0.5f * GRAVITY_MPS2 * dt_s) * dt_s;
    const float ground_m = ground_at(around, horse_at(horse));
    if (body->pos.z <= ground_m && body->vel.z < 0) {
        body->pos.z = ground_m;
        body->vel.z = 0;
        body->grounded = true;
        change_to(&horse->jump, HORSE_JUMP_LANDS);
    }
    horse->walker.at_m = horse_at(horse);
}
