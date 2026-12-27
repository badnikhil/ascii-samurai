/* fight_feet_parts: what the files of the feet share among themselves; nobody else includes it.
 * fight_feet.c moves the feet, fight_steps.c finds the next step, fight_press.c where he presses on
 * the ground so that his weight goes where the step takes him. */
#ifndef FIGHT_FEET_PARTS_H
#define FIGHT_FEET_PARTS_H
#include "fight_feet.h"
#include "physics_constants.h"

/* The guard, in lengths of the leg (0.81 m for her) from under the hips: 0.45 m long and 0.2 m
 * across, with the hind foot turned out. Taste, by the guard of kendo, a little wider. */
#define AHEAD 0.278f
#define BESIDE 0.123f
#define HIND_FOOT_RAD 0.55f
#define LONGEST 1.02f /* from the other foot */
#define GOES_FROM_MPS 0.05f
#define STRIDES_FROM_MPS 0.75f
#define FASTEST_MPS 1.1f /* walking */
#define RUN_MPS 3.6f
#define RUN_FLIGHT_S 0.05f /* the next foot leaves so long before this one lands */
#define RUN_BRAKES 1.3f    /* against how he drives */
#define RUN_LONGEST 1.25f
#define RUN_DRIVES_M 0.65f /* the leg pushes as if he stood so much farther back */
#define SOLE_BACK_M 0.03f

typedef struct {
    FighterFoot *foot;
    const FeetWish *wish; /* no faster than legs carry him */
    const BodyBuild *build;
    const Terrain *terrain;
    float leg_m, omega; /* of the body as a pendulum on its feet, 1/s */
} Feet;

typedef struct {
    int32_t side; /* the foot that goes */
    Vec2 to;
    float step_s;
    bool at_once; /* else when the other foot bears him */
    bool strides; /* past the other foot, his weight ahead of him */
} FootPlan;

/* the hind one of the guard */
static inline bool is_hind(int32_t side) {
    return side == SIDE_LEFT;
}

static inline Vec2 level(Vec3 v) {
    return (Vec2){ v.x, v.y };
}

static inline Vec3 on_ground(const Terrain *terrain, Vec2 at) {
    return (Vec3){ at.x, at.y, terrain_height(terrain, at.x, at.y) };
}

static inline float omega_of(const BodyBuild *build) {
    return sqrtf(GRAVITY_MPS2 / (0.95f * build->hip_m));
}

/* the way he faces, faster than he walks */
static inline bool runs(const FeetWish *wish) {
    const Vec2 fwd = { cosf(wish->face_rad), sinf(wish->face_rad) };
    return !wish->cuts && vec2_dot(wish->wanted_mps, fwd) > RUNS_FROM_MPS;
}

static inline FeetWish within_legs(const FeetWish *wish) {
    FeetWish out = *wish;
    const float mps = vec2_len(wish->wanted_mps);
    const float most_mps = runs(wish) ? RUN_MPS : FASTEST_MPS;
    out.wanted_mps = vec2_scale(wish->wanted_mps, fminf(1, most_mps / fmaxf(mps, 1e-6f)));
    return out;
}

/* faster than a guard can shuffle, and the way he faces */
static inline bool goes_ahead(const FeetWish *wish) {
    const Vec2 fwd = { cosf(wish->face_rad), sinf(wish->face_rad) };
    const float ahead_mps = vec2_dot(wish->wanted_mps, fwd);
    return ahead_mps > STRIDES_FROM_MPS && ahead_mps > 0.8f * vec2_len(wish->wanted_mps);
}

/* So far ahead of the foot that stays his weight must be to reach the next one in time, when he
 * presses on that heel. */
static inline float runs_from_m(const Feet *f, float pace_m, float step_s) {
    return (pace_m + SOLE_BACK_M) * expf(-f->omega * step_s) - SOLE_BACK_M;
}

static inline float toes_of(const Feet *f, int32_t side) {
    return f->wish->face_rad + (is_hind(side) ? side_sign(side) * HIND_FOOT_RAD : 0);
}

/* from the other foot to this one, on guard */
static inline Vec2 guard_from(const Feet *f, int32_t side) {
    const Vec2 fwd = { cosf(f->wish->face_rad), sinf(f->wish->face_rad) };
    const float ahead_m = (is_hind(side) ? -2 : 2) * AHEAD * f->leg_m;
    const float left_m = side_sign(side) * 2 * BESIDE * f->leg_m;
    return (Vec2){ ahead_m * fwd.x - left_m * fwd.y, ahead_m * fwd.y + left_m * fwd.x };
}

/* one leg does not go through the other: not nearer to its line than half the guard is wide */
static inline Vec2 on_own_side(const Feet *f, int32_t side, Vec2 to) {
    const Vec2 left = { -sinf(f->wish->face_rad), cosf(f->wish->face_rad) };
    const float out_m = side_sign(side) * vec2_dot(vec2_sub(to, level(f->foot[1 - side].to)), left);
    const float lacks_m = fmaxf(BESIDE * f->leg_m - out_m, 0);
    return vec2_add(to, vec2_scale(left, side_sign(side) * lacks_m));
}

/* fight_steps.c: the step he would take now; false: none. `falls`: fight_feet_falls_to */
bool feet_next_step(const Feet *f, Vec2 falls, FootPlan *plan);
int32_t feet_leading(const Feet *f);

/* fight_press.c */
Vec2 feet_press_between(const Feet *f, int32_t stands, Vec2 to, Vec2 falls, float in_s);
Vec2 feet_weight_goal(const Feet *f, Vec2 stands, Vec2 lands, Vec2 way);
Vec2 feet_on_sole(const FighterFoot *foot, Vec2 want, const BodyBuild *build);
#endif
