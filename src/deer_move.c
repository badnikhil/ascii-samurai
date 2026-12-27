/* deer_move: how a herd goes over the ground: where each wants to go in its mood, its leaps, and
 * its body among the others. A part of deer.c. */
#include "deer_parts.h"
#include "physics_constants.h"

#define WALK_MPS 0.95f
#define NIBBLE_MPS 0.30f
#define LEAVES_MPS 1.5f
#define TROT_MPS 3.2f
#define LEAP_UP_MPS 2.7f
#define DODGE_MPS 6.0f
#define DODGE_UP_MPS 2.8f
#define BLADE_REACH_M 2.6f /* from her middle, with a step into the cut */
#define LEAPS_OVER_M 1.0f
#define STEPS_OVER_M 0.25f
#define ELBOW_ROOM_M 0.55f
#define SHIFTS_MPS 1.5f
#define KEEPS_OFF_MPS 26.0f /* the push away from what it flees, at a touch */
#define KEEPS_OFF_M 5.0f
#define BOUNDS_MPS 8.0f
#define TURNS_RADPS 0.6f /* on the spot: no quicker than its hooves are set down anew */
#define COMES_MPS 0.60f  /* up to her */
#define COMES_TO_M 2.1f
#define BALL_UP 0.66f
#define BALL_APART 0.36f
#define LIES_LOWER 0.42f /* of the withers: its balls, when it lies */

static const WalkerLimits AT_EASE = { 1.2f, 2.0f, 2.5f, 1.4f };
static const WalkerLimits IN_FRIGHT = { 11.0f, 7.0f, 9.0f, 6.5f };

static Vec2 wanted_mps(const Moment *now, const Deer *deer, int32_t self);
static bool leap_from_blade(const Moment *now, Deer *deer);
static void leap(Deer *deer, Vec2 vel_mps, float up_mps);
static void turn_round(const DeerHerd *herd, Deer *deer);
static void turn_on_the_spot(Deer *deer, float dt_s);

/* at the end of its lane, in a parade */
static void turn_round(const DeerHerd *herd, Deer *deer) {
    const float NEAR_M = 2;
    if (deer->mood != DEER_PARADES || herd->parade_mps <= 0 ||
        vec2_len(vec2_sub(deer->goal_m, at_of(deer))) > NEAR_M) {
        return;
    }
    const Vec2 ends = vec2_sub(herd->parade_m[1], herd->parade_m[0]);
    const bool is_forth =
        vec2_dot(vec2_sub(deer->goal_m, herd->parade_m[0]), ends) > 0.5f * vec2_dot(ends, ends);
    deer->goal_m = vec2_add(deer->goal_m, vec2_scale(ends, is_forth ? -1.0f : 1.0f));
}

static Vec2 wanted_mps(const Moment *now, const Deer *deer, int32_t self) {
    const DeerHerd *herd = now->herd;
    const Vec2 at = at_of(deer);
    Vec2 wants = { 0, 0 };
    float ahead_m = 1.2f;
    WayAhead way = { now->around->land.terrain,
                     now->around->colliders,
                     0.8f * deer->body.radius_m,
                     STEEPEST,
                     WADES_M,
                     STEPS_OVER_M, false, 0 };
    switch (deer->mood) {
    case DEER_GRAZES: /* a few steps now and then, nose down */
        if (fmodf(deer->mood_s + (float)self * 1.7f, 6.5f) < 1.6f) {
            const Vec2 on = vec2_rot((Vec2){ NIBBLE_MPS, 0 }, deer->walker.heading_rad);
            const Vec2 back = steer_to(at, deer_place_in_herd(herd, herd->pasture_m, self),
                                       0.6f * NIBBLE_MPS, FAR_FROM_PLACE_M);
            wants = vec2_add(on, herd->is_away ? (Vec2){ 0, 0 } : back);
        }
        break;
    case DEER_WALKS:
        wants =
            steer_to(at, deer->goal_m, deer->kind == DEER_FAWN ? 1.3f * WALK_MPS : WALK_MPS, 0.8f);
        break;
    case DEER_PARADES: return vec2_scale(vec2_norm(vec2_sub(deer->goal_m, at)), herd->parade_mps);
    case DEER_LEAVES: {
        const float hurry = (deer->alarm - DEER_LEAVES_AT) / (DEER_FLEES_AT - DEER_LEAVES_AT);
        wants = steer_from(at, deer->feared_m, lerpf(LEAVES_MPS, TROT_MPS, clampf(hurry, 0, 1)));
        ahead_m = 3;
        break;
    }
    case DEER_FLEES:
        wants = steer_to(at, deer->goal_m, DEER_BUILD[deer->kind].runs_mps, 10);
        wants = vec2_scale(vec2_norm(wants), fmaxf(vec2_len(wants), 5));
        /* round what it fears, not past it */
        const float gap_m = vec2_len(vec2_sub(at, deer->feared_m));
        wants = vec2_add(
            wants, steer_apart(at, deer->feared_m, gap_m, KEEPS_OFF_MPS, KEEPS_OFF_M));
        const float most_mps = DEER_BUILD[deer->kind].runs_mps;
        wants = vec2_scale(vec2_norm(wants), fminf(vec2_len(wants), most_mps));
        way.steps_over_m = LEAPS_OVER_M;
        ahead_m = 6;
        break;
    case DEER_DRINKS:
        return vec2_len(vec2_sub(deer->goal_m, at)) < 0.2f
                   ? (Vec2){ 0, 0 }
                   : steer_to(at, deer->goal_m, 0.6f * WALK_MPS, 0.6f);
    case DEER_ATTENDS: { /* a few steps nearer to her who stands still */
        const Vec2 over = vec2_sub(deer->goal_m, at);
        const float far_m = vec2_len(over);
        const float near_m = COMES_TO_M + (deer->walker.speed_mps > 0.05f ? 0 : 0.35f);
        const bool goes = far_m > near_m;
        return goes ? vec2_scale(over, COMES_MPS / far_m) : (Vec2){ 0, 0 };
    }
    default: break;
    }
    if (vec2_dot(wants, wants) == 0) {
        return wants;
    }
    const float push = deer->mood == DEER_FLEES ? 3.0f : 0.5f;
    for (int32_t i = 0; i < herd->count; i++) {
        if (i != self) {
            const float gap_m = vec2_len(vec2_sub(at, now->seen.at_m[i])) - 2 * ELBOW_ROOM_M;
            wants = vec2_add(wants, steer_apart(at, now->seen.at_m[i], gap_m, push, 0.5f));
        }
    }
    return steer_clear(&way, at, wants, ahead_m);
}

void deer_go(const Moment *now, Deer *deer, int32_t self) {
    turn_round(now->herd, deer);
    const DeerSurroundings *around = now->around;
    const EntitySurroundings among = { around->land.terrain, around->colliders };
    Entity *body = &deer->body;
    deer->leap_s -= around->dt_s;
    if (body->grounded && !leap_from_blade(now, deer)) {
        const bool runs = deer->mood == DEER_FLEES || deer->mood == DEER_LEAVES ||
                          deer->walker.speed_mps > TROT_MPS;
        const bool is_up = deer->gait.lies <= 0; /* first it gets on its legs */
        const Vec2 wants = is_up ? wanted_mps(now, deer, self) : (Vec2){ 0, 0 };
        walker_steer(&deer->walker, wants, runs ? &IN_FRIGHT : &AT_EASE, around->dt_s);
        if (is_up && vec2_dot(wants, wants) == 0) {
            turn_on_the_spot(deer, around->dt_s);
        }
        const Vec2 vel = walker_vel(&deer->walker);
        body->vel = (Vec3){ vel.x, vel.y, 0 };
        const float goes_mps = deer->walker.speed_mps;
        if (deer->mood == DEER_FLEES && goes_mps > 5) {
            /* what is low lies in its way, or only so, as frightened deer do */
            const WayAhead low = {
                around->land.terrain, around->colliders, 0.1f, 9, 9, STEPS_OVER_M, false, 0
            };
            const float ahead_m = 0.30f * goes_mps;
            const bool is_barred =
                !way_is_free(&low, at_of(deer), vec2_scale(vel, 1 / goes_mps), ahead_m);
            /* in the air it cannot push: first it gets away */
            const bool bounds = deer->leap_s <= 0 && goes_mps > BOUNDS_MPS;
            if (is_barred || bounds) {
                deer->leap_s = rng_range(&now->herd->rng, 1.1f, 3.0f);
                leap(deer, vel,
                     is_barred ? sqrtf(2 * GRAVITY_MPS2 * (LEAPS_OVER_M + 0.2f))
                               : LEAP_UP_MPS * rng_range(&now->herd->rng, 0.7f, 1.1f));
            }
        }
    } else if (!body->grounded) { /* in the air it can only turn */
        const Vec2 vel = { body->vel.x, body->vel.y };
        const float gap = remainderf(atan2f(vel.y, vel.x) - deer->walker.heading_rad, TAU_F);
        const float most = 6 * around->dt_s;
        deer->walker.heading_rad += vec2_len(vel) > 0.5f ? clampf(gap, -most, most) : 0;
    }
    entity_step(body, &among, around->dt_s);
    deer->walker.at_m = at_of(deer);
    if (body->grounded) { /* a wall takes the speed that led into it */
        const float c = cosf(deer->walker.heading_rad), s = sinf(deer->walker.heading_rad);
        deer->walker.speed_mps = fmaxf(body->vel.x * c + body->vel.y * s, 0);
    }
}

static void turn_on_the_spot(Deer *deer, float dt_s) {
    if (deer->mood != DEER_DRINKS && deer->mood != DEER_ATTENDS && deer->mood != DEER_BOWS) {
        return;
    }
    const float gap = remainderf(deer->faces_rad - deer->walker.heading_rad, TAU_F);
    const float most = TURNS_RADPS * dt_s;
    deer->walker.heading_rad =
        remainderf(deer->walker.heading_rad + clampf(gap, -most, most), TAU_F);
}

/* it does not wait to see whether the blade would reach it */
static bool leap_from_blade(const Moment *now, Deer *deer) {
    const Entity *her = now->around->her;
    if (!her || !now->around->she_cuts) {
        return false;
    }
    const Vec2 away = vec2_sub(at_of(deer), (Vec2){ her->pos.x, her->pos.y });
    if (vec2_len(away) > BLADE_REACH_M + BALL_APART * deer->gait.shoulder_m) {
        return false;
    }
    deer->alarm = DEER_ALARM_MOST;
    deer->feared_m = (Vec2){ her->pos.x, her->pos.y };
    const Vec2 out = vec2_dot(away, away) > 0 ? vec2_norm(away) : (Vec2){ 1, 0 };
    leap(deer, vec2_scale(out, DODGE_MPS), DODGE_UP_MPS);
    return true;
}

static void leap(Deer *deer, Vec2 vel_mps, float up_mps) {
    deer->body.vel = (Vec3){ vel_mps.x, vel_mps.y, up_mps };
    deer->body.grounded = false;
}

/* two that touch: each goes half of the way out, sideways, no faster than one shifts */
void deer_keep_apart(DeerHerd *herd) {
    for (int32_t i = 0; i < herd->count; i++) {
        for (int32_t k = i + 1; k < herd->count; k++) {
            Entity *a = &herd->deer[i].body, *b = &herd->deer[k].body;
            const Vec2 way = { b->pos.x - a->pos.x, b->pos.y - a->pos.y };
            const float inside_m = a->radius_m + b->radius_m + 0.15f - vec2_len(way);
            if (inside_m <= 0) {
                continue;
            }
            const Vec2 side = vec2_dot(way, way) > 0 ? vec2_norm(way) : (Vec2){ 1, 0 };
            const float by_m = fminf(0.5f * inside_m, SHIFTS_MPS * SIM_DT_S);
            a->pos.x -= side.x * by_m;
            a->pos.y -= side.y * by_m;
            b->pos.x += side.x * by_m;
            b->pos.y += side.y * by_m;
        }
    }
}

Vec3 deer_ball_of(const Deer *deer, int32_t ball, Vec3 pos) {
    const float h = DEER_BUILD[deer->kind].shoulder_m,
                along = (ball == 0 ? 1 : -1) * BALL_APART * h;
    return (Vec3){ pos.x + cosf(deer->walker.heading_rad) * along,
                   pos.y + sinf(deer->walker.heading_rad) * along,
                   pos.z + (BALL_UP - LIES_LOWER * deer->gait.lies) * h };
}

void deer_carry_balls(const Deer *deer, Bodies *bodies, float dt_s) {
    for (int32_t ball = 0; ball < DEER_BALLS; ball++) {
        const BodyId id = deer->balls[ball];
        if (id != BODY_NONE) {
            bodies_carry(bodies, id, bodies_pos_at(bodies, id, 1),
                         deer_ball_of(deer, ball, deer->body.pos), dt_s);
        }
    }
}

void deer_keep_out(const DeerHerd *herd, Entity *walker) {
    for (int32_t i = 0; i < herd->count; i++) {
        const Deer *deer = &herd->deer[i];
        const float h = DEER_BUILD[deer->kind].shoulder_m;
        for (int32_t ball = 0; ball < DEER_BALLS; ball++) {
            const Vec3 at = deer_ball_of(deer, ball, deer->body.pos);
            const Vec2 away = { walker->pos.x - at.x, walker->pos.y - at.y };
            const float far_m = vec2_len(away), near_m = walker->radius_m + BALL_RADIUS * h;
            const bool is_level = walker->pos.z < at.z + BALL_RADIUS * h &&
                                  walker->pos.z + walker->height_m > at.z - BALL_RADIUS * h;
            if (far_m >= near_m || far_m == 0 || !is_level) {
                continue;
            }
            const Vec2 out = vec2_scale(away, 1 / far_m);
            const float into_mps = fminf(walker->vel.x * out.x + walker->vel.y * out.y, 0);
            walker->pos.x += out.x * (near_m - far_m);
            walker->pos.y += out.y * (near_m - far_m);
            walker->vel.x -= out.x * into_mps;
            walker->vel.y -= out.y * into_mps;
        }
    }
}

/* it gives way to her, not she to it */
void deer_give_way(const DeerSurroundings *around, Deer *deer) {
    if (!around->her) {
        return;
    }
    Entity *body = &deer->body;
    const Vec2 away = { body->pos.x - around->her->pos.x, body->pos.y - around->her->pos.y };
    const float near_m = body->radius_m + around->her->radius_m, far_m = vec2_len(away);
    if (far_m < near_m) {
        const Vec2 by = vec2_scale(vec2_norm(away), near_m - far_m);
        body->pos.x += by.x;
        body->pos.y += by.y;
        entity_go_around(body, around->colliders);
    }
}
