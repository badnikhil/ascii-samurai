/* One bird in the air. What it wants is a velocity; what it gets is decided by weight, drag and the
 * power of its wings, all for each kilogram:
 *
 *   drag in level flight  D(v) = g / (2 G) * ((v / c)^2 + (c / v)^2)   least at its cruise c, where
 *                         it glides G metres for each one it sinks: the first part is the friction of
 *                         the air, the second the price of being carried, dear when it is slow
 *   power its wings give  P = v . a + g * v_up + D(v) * v              never more than P_most
 *
 * and P_most is what lifts it by `climbs_mps` at its cruise. Below a part of that it only glides. */
#include <math.h>

#include "fowl.h"
#include "physics_constants.h"

#define G ((float)GRAVITY_MPS2)
#define SLOWEST 0.45f /* of its cruise: slower the drag is no longer reckoned higher */
#define GLIDES_BELOW 0.30f
#define BEATS_FROM 0.42f
#define BOUNDS_S 0.42f   /* a small bird beats its wings, then shuts them, and again */
#define BOUNDS_BEATS 0.62f
#define NEAR_M 3.0f      /* those it flies with */
#define KEEPS_M 0.55f    /* and their distance, for a sparrow; as much more as another is larger */
#define LOOKS_AHEAD_S 0.9f
#define CLEARS_M 0.7f
#define DODGES_M 2.2f
#define HER_ROOM_M 1.5f
#define TOUCHES_M 0.16f
#define GROUND_WIDE_M 1.9f /* a flock that feeds */

static Vec3 wanted(const Fowls *fowls, const FowlFlock *flock, const Fowl *bird,
                   const FowlSurroundings *around, Vec3 seat);
static Vec3 with_the_flock(const Fowls *fowls, const FowlFlock *flock, const Fowl *bird);
static Vec3 clear_of_things(const FowlFlock *flock, const Fowl *bird, Vec3 want, int32_t tree,
                            const FowlSurroundings *around);
static void moved_by_its_wings(Fowl *bird, Vec3 want, float dt_s);
static void holds_itself(Fowl *bird, Vec3 before_mps, float dt_s);
static void beats_wings(Fowl *bird, float dt_s);

static float size_of(FowlKind kind) { /* against a sparrow */
    return FOWL_BUILD[kind].body_m / FOWL_BUILD[FOWL_SPARROW].body_m;
}

static Vec3 its_seat(const Fowls *fowls, const FowlFlock *flock, const Fowl *bird,
                     const FowlSurroundings *around) {
    if (!flock->to_ground) {
        return fowl_seat_on(&fowls->roosts[flock->roost], bird, flock->count, around);
    }
    if (flock->kind == FOWL_HERON) {
        return fowls->shallows[flock->ground];
    }
    const float turn = TAU_F * fowl_own(bird, 0x9a11u);
    const float far_m = GROUND_WIDE_M * sqrtf(fowl_own(bird, 0x9a12u));
    const Vec3 middle = fowls->grounds[flock->ground];
    const Vec2 at = { middle.x + far_m * cosf(turn), middle.y + far_m * sinf(turn) };
    return (Vec3){ at.x, at.y, terrain_height(around->land.terrain, at.x, at.y) };
}

void fowl_take_off(Fowl *bird, const FowlFlock *flock) {
    const FowlBuild *build = &FOWL_BUILD[bird->kind];
    Vec2 away = vec2_sub((Vec2){ bird->now.at.x, bird->now.at.y },
                         (Vec2){ flock->feared.x, flock->feared.y });
    if (flock->mood != FLOCK_BURSTS) {
        away = vec2_sub((Vec2){ bird->seat.x, bird->seat.y },
                        (Vec2){ bird->now.at.x, bird->now.at.y });
    }
    away = vec2_rot(vec2_norm(away), 1.1f * (fowl_own(bird, bird->started + 7) - 0.5f));
    bird->sits = bird->goes = false;
    bird->started++;
    bird->does_s = 0;
    bird->mps = (Vec3){ 0.7f * build->leaps_mps * away.x, 0.7f * build->leaps_mps * away.y,
                        build->leaps_mps };
    bird->now.beat_rad = PI_F * fowl_own(bird, bird->started);
}

void fowl_fly(Fowls *fowls, const FowlFlock *flock, Fowl *bird, const FowlSurroundings *around) {
    const float dt_s = around->dt_s;
    const bool lands = flock->mood == FLOCK_COMES_DOWN;
    if (lands) {
        bird->seat = its_seat(fowls, flock, bird, around);
    }
    bird->does_s += dt_s;
    const Vec3 before_mps = bird->mps;
    const int32_t tree = lands && !flock->to_ground ? fowls->roosts[flock->roost].tree
                                                    : FOWL_NOWHERE;
    Vec3 want = wanted(fowls, flock, bird, around, bird->seat);
    want = vec3_add(want, with_the_flock(fowls, flock, bird));
    want = clear_of_things(flock, bird, want, tree, around);
    moved_by_its_wings(bird, want, dt_s);
    fowl_keep_out(around, &bird->now.at, &bird->mps);
    const float left_m = vec3_len(vec3_sub(bird->seat, bird->now.at));
    const float slows_m = 1.1f * size_of(bird->kind) * 0.35f + 0.8f;
    const float flares = lands ? 1 - smoothf(0.5f * slows_m, 1.6f * slows_m, left_m) : 0;
    bird->now.flares = fowl_ease(bird->now.flares, flares, 9, dt_s);
    holds_itself(bird, before_mps, dt_s);
    beats_wings(bird, dt_s);
    if (lands && left_m < TOUCHES_M * sqrtf(size_of(bird->kind)) + vec3_len(bird->mps) * dt_s) {
        bird->sits = true;
        bird->mps = (Vec3){ 0, 0, 0 };
        bird->hops_from = bird->now.at;
        bird->does = FOWL_NOWHERE; /* fowl_ground.c: its feet reach the place */
        bird->does_s = 0;
        bird->until_s = 0.16f;
    }
}

static Vec3 wanted(const Fowls *fowls, const FowlFlock *flock, const Fowl *bird,
                   const FowlSurroundings *around, Vec3 seat) {
    (void)around;
    const FowlBuild *build = &FOWL_BUILD[bird->kind];
    const Vec3 at = bird->now.at;
    if (flock->mood == FLOCK_BURSTS) {
        const Vec2 away = vec2_norm((Vec2){ at.x - flock->feared.x, at.y - flock->feared.y });
        const Vec2 own = vec2_rot(away, 1.6f * (fowl_own(bird, 0xb0u) - 0.5f));
        const float mps = 0.8f * build->cruise_mps;
        return (Vec3){ mps * own.x, mps * own.y, 1.6f * build->climbs_mps };
    }
    if (flock->mood == FLOCK_COMES_DOWN) {
        const Vec3 way_in = flock->to_ground ? (Vec3){ 0, 0, 1 }
                                             : fowls->roosts[flock->roost].way_in;
        const Vec3 off = vec3_sub(seat, at);
        const float over_m = 0.30f * hypotf(off.x, off.y);
        const float reach_m = bird->kind == FOWL_HERON ? fminf(over_m, 1.5f) : fminf(over_m, 2.5f);
        const Vec3 aim = vec3_add(off, vec3_scale(way_in, reach_m));
        const float left_m = vec3_len(off);
        const float mps = fminf(build->cruise_mps, 0.5f + sqrtf(0.7f * build->pulls_mps2 * left_m));
        return vec3_scale(vec3_norm(aim), mps);
    }
    /* round and round, each on a way of its own */
    const Vec2 from = { at.x - flock->round.x, at.y - flock->round.y };
    const float r = fmaxf(vec2_len(from), 0.1f);
    const float own_m = flock->round_m * (1 + 0.35f * (fowl_own(bird, 0xb1u) - 0.5f));
    const float own_z = flock->round_z + 0.12f * flock->round_m * (fowl_own(bird, 0xb2u) - 0.5f);
    const float out_mps = clampf(1.2f * (own_m - r), -0.6f * build->cruise_mps,
                                 0.6f * build->cruise_mps);
    const float on_mps = flock->side * build->cruise_mps;
    return (Vec3){ (-on_mps * from.y + out_mps * from.x) / r,
                   (on_mps * from.x + out_mps * from.y) / r, 0.9f * (own_z - at.z) };
}

/* Reynolds: not too near, the way the others go, towards their middle. And a will of its own, or a
 * flock would be a ball. */
static Vec3 with_the_flock(const Fowls *fowls, const FowlFlock *flock, const Fowl *bird) {
    Vec3 apart = { 0, 0, 0 }, way = { 0, 0, 0 }, middle = { 0, 0, 0 };
    const float keeps_m = KEEPS_M * sqrtf(size_of(bird->kind));
    float others = 0;
    for (int32_t i = 0; i < flock->count; i++) {
        const Fowl *other = &fowls->all[flock->first + i];
        const Vec3 off = vec3_sub(bird->now.at, other->now.at);
        const float far_m = vec3_len(off);
        if (other == bird || other->sits || far_m > NEAR_M) {
            continue;
        }
        others += 1;
        way = vec3_add(way, vec3_sub(other->mps, bird->mps));
        middle = vec3_sub(middle, off);
        if (far_m < keeps_m) {
            const float push = 5 * (1 - far_m / keeps_m) / fmaxf(far_m, 0.02f);
            apart = vec3_add(apart, vec3_scale(off, push));
        }
    }
    const float loose = flock->mood == FLOCK_COMES_DOWN ? 0.25f : 1;
    Vec3 sum = vec3_scale(apart, loose);
    if (others > 0) {
        sum = vec3_add(sum, vec3_scale(way, loose * 0.35f / others));
        sum = vec3_add(sum, vec3_scale(middle, loose * 0.45f / others));
    }
    const float t = bird->does_s, stray = loose * 0.16f * FOWL_BUILD[bird->kind].cruise_mps;
    const float a = TAU_F * fowl_own(bird, 0xb3u), b = TAU_F * fowl_own(bird, 0xb4u);
    return vec3_add(sum, (Vec3){ stray * sinf(2.3f * t + a), stray * sinf(1.9f * t + b),
                                 0.6f * stray * sinf(2.9f * t + a + b) });
}

/* over roofs and crowns, or round them when they are too steep for it; out of the way of arrows */
static Vec3 clear_of_things(const FowlFlock *flock, const Fowl *bird, Vec3 want, int32_t tree,
                            const FowlSurroundings *around) {
    const FowlBuild *build = &FOWL_BUILD[bird->kind];
    const Vec3 at = bird->now.at;
    const float left_m = vec3_len(vec3_sub(bird->seat, at));
    for (int32_t i = 1; i <= 3; i++) {
        const float in_s = LOOKS_AHEAD_S * (float)i / 3;
        const Vec3 there = vec3_add(at, vec3_scale(bird->mps, in_s));
        if (flock->mood == FLOCK_COMES_DOWN &&
            vec3_len(bird->mps) * in_s > left_m - 1.5f) { /* it stops before that */
            break;
        }
        const float over_m = fowl_top_m(around, (Vec2){ there.x, there.y }, tree) + CLEARS_M -
                             there.z;
        if (over_m <= 0) {
            continue;
        }
        want.z = fmaxf(want.z, bird->mps.z + over_m / in_s);
        if (over_m / in_s > build->climbs_mps) { /* too steep: slower, and to one side */
            const Vec2 ahead = vec2_norm((Vec2){ bird->mps.x, bird->mps.y });
            const float side = fowl_own(bird, 0xb5u) < 0.5f ? 1 : -1;
            const Vec2 aside = { -ahead.y * side, ahead.x * side };
            const float mps = 0.6f * build->cruise_mps;
            want.x = 0.35f * want.x + mps * aside.x;
            want.y = 0.35f * want.y + mps * aside.y;
        }
        break;
    }
    for (int32_t i = 0; i < around->threat_count; i++) {
        const FowlThreat *threat = &around->threats[i];
        if (!threat->is_shot) {
            continue;
        }
        const Vec3 off = vec3_sub(at, threat->at);
        const float in_s =
            vec3_dot(off, threat->mps) / fmaxf(vec3_dot(threat->mps, threat->mps), 1);
        const Vec3 miss = vec3_sub(off, vec3_scale(threat->mps, clampf(in_s, 0, 1)));
        if (in_s > 0 && in_s < 1 && vec3_len(miss) < DODGES_M) {
            want = vec3_add(want, vec3_scale(vec3_norm(miss), build->cruise_mps));
        }
    }
    const Vec3 off = vec3_sub(at, vec3_add(around->her, (Vec3){ 0, 0, 1 }));
    if (vec3_len(off) < HER_ROOM_M) {
        want = vec3_add(want, vec3_scale(vec3_norm(off), 0.8f * build->cruise_mps));
    }
    return want;
}

static void moved_by_its_wings(Fowl *bird, Vec3 want, float dt_s) {
    const FowlBuild *build = &FOWL_BUILD[bird->kind];
    Vec3 pull = vec3_scale(vec3_sub(want, bird->mps), 1 / build->answers_s);
    const float asks = vec3_len(pull);
    if (asks > build->pulls_mps2) {
        pull = vec3_scale(pull, build->pulls_mps2 / asks);
    }
    const float mps = vec3_len(bird->mps);
    const float part = fmaxf(mps / build->cruise_mps, SLOWEST);
    const float drag = G / (2 * build->glides) * (part * part + 1 / (part * part));
    const float most = G * build->climbs_mps + G / build->glides * build->cruise_mps;
    const float power = vec3_dot(bird->mps, pull) + G * bird->mps.z + drag * mps;
    if (power > most && mps > 0.1f) { /* it cannot: slower along its way, and so it climbs less */
        pull = vec3_sub(pull, vec3_scale(bird->mps, (power - most) / (mps * mps)));
    }
    bird->effort = clampf(power / most, 0, 1);
    bird->mps = vec3_add(bird->mps, vec3_scale(pull, dt_s));
    bird->now.at = vec3_add(bird->now.at, vec3_scale(bird->mps, dt_s));
}

/* It points where it goes, leans so that weight and turn together pull straight down through its
 * body, and stands up in the air to brake. */
static void holds_itself(Fowl *bird, Vec3 before_mps, float dt_s) {
    FowlPose *pose = &bird->now;
    const float level_mps = hypotf(bird->mps.x, bird->mps.y);
    float turns_radps = 0;
    if (level_mps > 0.4f) {
        const float off = remainderf(atan2f(bird->mps.y, bird->mps.x) - pose->heading_rad, TAU_F);
        const float turned = off * (1 - expf(-14 * dt_s));
        pose->heading_rad += turned;
        turns_radps = turned / dt_s;
    }
    const float rises = (bird->mps.z - before_mps.z) / dt_s;
    const float leans = atan2f(level_mps * turns_radps, fmaxf(G + rises, 0.4f * G));
    pose->bank_rad = fowl_ease(pose->bank_rad, clampf(-leans, -1.25f, 1.25f), 9, dt_s);
    const float slope = atan2f(bird->mps.z, fmaxf(level_mps, 0.5f));
    const float nose = clampf(0.55f * slope, -0.5f, 0.9f) + 0.85f * pose->flares;
    pose->pitch_rad = fowl_ease(pose->pitch_rad, nose, 10, dt_s);
    const float legs = 1 - pose->flares;
    pose->legs = fowl_ease(pose->legs, legs, bird->kind == FOWL_HERON ? 2.2f : 8, dt_s);
    /* a heron goes up with a long neck and draws it in on its way */
    pose->neck = fowl_ease(pose->neck, pose->flares, bird->kind == FOWL_HERON ? 0.9f : 6, dt_s);
    pose->reaches = fowl_ease(pose->reaches, 0, 9, dt_s);
    pose->look_rad = fowl_ease(pose->look_rad, 0, 6, dt_s);
}

static void beats_wings(Fowl *bird, float dt_s) {
    FowlPose *pose = &bird->now;
    const FowlBuild *build = &FOWL_BUILD[bird->kind];
    bool beats = bird->effort > (pose->beats > 0.5f ? GLIDES_BELOW : BEATS_FROM) ||
                 pose->flares > 0.5f;
    float open = 1;
    if (bird->kind == FOWL_SPARROW && bird->effort < 0.8f && pose->flares < 0.2f) {
        const float in = bird->does_s / BOUNDS_S + fowl_own(bird, 0xb6u);
        beats = in - floorf(in) < BOUNDS_BEATS;
        open = beats ? 1 : 0.15f;
    }
    const float wide = beats ? 0.55f + 0.45f * fmaxf(bird->effort, pose->flares) : 0;
    pose->beats = fowl_ease(pose->beats, wide, 12, dt_s);
    pose->open = fowl_ease(pose->open, open, bird->kind == FOWL_HERON ? 7 : 22, dt_s);
    /* not two of them beat alike */
    const float hz = build->beats_hz * (0.88f + 0.24f * fowl_own(bird, 0xb7u)) *
                     (0.85f + 0.25f * bird->effort);
    pose->beat_rad += TAU_F * hz * dt_s * (pose->beats > 0.05f ? 1 : 0);
}
