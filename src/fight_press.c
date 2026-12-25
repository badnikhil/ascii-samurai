/* fight_press: where he presses on the ground. A body on its feet is a pendulum upside down: it
 * runs away from where it is pressed, so that place alone moves him. */
#include "fight_feet_parts.h"

#define BRAKES_M 0.60f
#define LUNGE_BRAKES_M 0.30f
#define RUN_BRAKES_M 0.60f        /* one who comes in at a run */
#define BRAKES_CALM_FROM_MPS 1.2f /* on guard his weight sways so fast by itself */
#define BRAKES_FAST_FROM_MPS 0.2f
#define HOLDS_MPS2 9.0f /* straw soles on earth */
#define RUN_STEERS_S 0.60f
#define RUN_STEERS_MOST_M 0.20f
#define SHIFTS_CALM_PER_S 13.0f
#define SHIFTS_FAST_PER_S 26.0f
#define SOLE_HALF_M 0.03f
#define PRESS_AHEAD 0.8f /* of the way to the ball */
#define SUPPORT_EDGES 12

typedef struct { /* where the ground can press, by its edges, anticlockwise */
    Vec2 from[SUPPORT_EDGES], to[SUPPORT_EDGES];
    int32_t count;
} Support;

static Vec2 press_in_run(const FighterFoot foot[SIDE_COUNT], const FeetWish *wish,
                         const BodyBuild *build);
static Vec2 press_on_both(const Feet *f, Vec2 falls);
static Vec2 brakes(const FeetWish *wish);
static Support support_of(const FighterFoot foot[SIDE_COUNT], const BodyBuild *build);
static bool is_in(const Support *support, Vec2 at);
static Vec2 nearest_in(const Support *support, Vec2 want);
static Vec2 farthest_towards(const Support *support, Vec2 from, Vec2 want);
static float turns(Vec2 a, Vec2 b, Vec2 c);
static Vec2 nearest_on(Vec2 a, Vec2 b, Vec2 want);

Vec2 fight_feet_press_for(const FighterFoot foot[SIDE_COUNT], const FeetWish *wish,
                          const BodyBuild *build) {
    /* it only reads the feet */
    FighterFoot feet[SIDE_COUNT] = { foot[SIDE_LEFT], foot[SIDE_RIGHT] };
    const FeetWish slower = within_legs(wish);
    const Feet f = { feet, &slower, build, NULL, build->thigh_m + build->shank_m, omega_of(build) };
    const Vec2 falls = fight_feet_falls_to(&wish->hips, wish->hips_mps, build);
    if (!fight_foot_stands(&foot[SIDE_LEFT]) && !fight_foot_stands(&foot[SIDE_RIGHT])) {
        return level(wish->hips); /* in the air nothing pushes him */
    }
    if (runs(wish)) {
        return press_in_run(foot, wish, build);
    }
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        if (!fight_foot_stands(&foot[side])) {
            const Vec2 press =
                feet_press_between(&f, 1 - side, level(foot[side].to), falls, foot[side].left_s);
            return vec2_add(press, brakes(wish));
        }
    }
    return vec2_add(press_on_both(&f, falls), brakes(wish));
}

static Vec2 press_in_run(const FighterFoot foot[SIDE_COUNT], const FeetWish *wish,
                         const BodyBuild *build) {
    const Vec2 way = vec2_norm(wish->wanted_mps);
    const float lacks = vec2_len(wish->wanted_mps) - vec2_dot(wish->hips_mps, way);
    const Vec2 press = fight_feet_press(foot, vec2_sub(level(wish->hips), way), build);
    /* and against the side he drifts to, or he would run past where he wants to go */
    const Vec2 left = { -way.y, way.x };
    const float drifts_m = RUN_STEERS_S * vec2_dot(wish->hips_mps, left);
    const Vec2 drives =
        vec2_sub(vec2_scale(left, clampf(drifts_m, -RUN_STEERS_MOST_M, RUN_STEERS_MOST_M)),
                 vec2_scale(way, RUN_DRIVES_M * clampf(2 * lacks, -RUN_BRAKES, 1)));
    return vec2_add(press, drives);
}

/* over the foot that stays, as far as the next step will take; else between them */
static Vec2 press_on_both(const Feet *f, Vec2 falls) {
    const Vec2 left = level(f->foot[SIDE_LEFT].to), right = level(f->foot[SIDE_RIGHT].to);
    Vec2 goal = feet_weight_goal(f, left, right, (Vec2){ 0, 0 });
    FootPlan plan;
    if (feet_next_step(f, falls, &plan)) {
        const Vec2 stands = level(f->foot[1 - plan.side].to);
        const Vec2 lands = feet_weight_goal(f, stands, plan.to, f->wish->wanted_mps);
        const Vec2 sole = feet_on_sole(&f->foot[1 - plan.side], falls, f->build);
        const float share = expf(-f->omega * plan.step_s);
        goal = vec2_add(sole, vec2_scale(vec2_sub(lands, sole), share));
        if (plan.strides) {
            const Vec2 way = vec2_sub(plan.to, stands);
            const float from_m = runs_from_m(f, vec2_len(way), plan.step_s) + 0.05f;
            goal = vec2_add(stands, vec2_scale(vec2_norm(way), from_m));
        }
    }
    const float shifts_per_s =
        lerpf(SHIFTS_CALM_PER_S, SHIFTS_FAST_PER_S, clampf(f->wish->hurry, 0, 1));
    Vec2 speed = vec2_scale(vec2_sub(goal, falls), shifts_per_s);
    if (vec2_dot(vec2_sub(goal, falls), f->wish->wanted_mps) > 0) {
        speed = vec2_add(speed, f->wish->wanted_mps);
    }
    const Vec2 press = vec2_sub(falls, vec2_scale(speed, 1 / f->omega));
    const Support support = support_of(f->foot, f->build);
    return farthest_towards(&support, falls, press);
}

/* where his weight should be when that foot is down: half way, or farther if he goes on */
Vec2 feet_weight_goal(const Feet *f, Vec2 stands, Vec2 lands, Vec2 way) {
    if (goes_ahead(f->wish) && !f->wish->cuts) { /* over the foot that comes down, and on */
        return vec2_add(lands, vec2_scale(way, 0.06f));
    }
    const Vec2 apart = vec2_sub(lands, stands);
    const float on = vec2_dot(apart, way) > 0 ? fminf(vec2_len(way), 0.8f) * 0.3f : 0;
    const Vec2 toes = vec2_scale((Vec2){ cosf(f->wish->face_rad), sinf(f->wish->face_rad) },
                                 0.35f * f->build->ball_ahead_m);
    return vec2_add(vec2_add(stands, toes), vec2_scale(apart, 0.5f + on));
}

/* On one foot his weight runs away from it, e-fold in 1 / omega: the place on that sole from
 * where it runs to its goal in time. */
Vec2 feet_press_between(const Feet *f, int32_t stands, Vec2 to, Vec2 falls, float in_s) {
    const Vec2 goal = feet_weight_goal(f, level(f->foot[stands].to), to, f->wish->wanted_mps);
    const float grows = expf(f->omega * fmaxf(in_s, 0.02f));
    const Vec2 press = vec2_scale(vec2_sub(vec2_scale(falls, grows), goal), 1 / (grows - 1));
    return feet_on_sole(&f->foot[stands], press, f->build);
}

/* A leg that is set out ahead takes speed out of him that he does not want: as if he pressed so
 * much farther ahead. */
static Vec2 brakes(const FeetWish *wish) {
    const Vec2 over = vec2_sub(wish->hips_mps, wish->wanted_mps);
    const float mps = vec2_len(over);
    /* the front leg in a lunge, and harder the faster he comes */
    const float lunge_m = lerpf(LUNGE_BRAKES_M, RUN_BRAKES_M, clampf(mps - RUNS_FROM_MPS, 0, 1));
    const float most_m = wish->cuts ? lunge_m : BRAKES_M;
    const float from_mps =
        lerpf(BRAKES_CALM_FROM_MPS, BRAKES_FAST_FROM_MPS, clampf(wish->hurry, 0, 1));
    return vec2_scale(over, most_m * clampf(mps - from_mps, 0, 1) / fmaxf(mps, 1e-6f));
}

Vec2 fight_feet_press(const FighterFoot foot[SIDE_COUNT], Vec2 want, const BodyBuild *build) {
    const Support support = support_of(foot, build);
    return nearest_in(&support, want);
}

Vec2 fight_feet_push(Vec3 hips, Vec2 press, const BodyBuild *build) {
    const float omega = omega_of(build);
    const Vec2 push = vec2_scale(vec2_sub(level(hips), press), omega * omega);
    return vec2_scale(push, fminf(1, HOLDS_MPS2 / fmaxf(vec2_len(push), 1e-6f)));
}

Vec2 fight_feet_falls_to(const Vec3 *hips, Vec2 hips_mps, const BodyBuild *build) {
    return vec2_add(level(*hips), vec2_scale(hips_mps, 1 / omega_of(build)));
}

Vec2 feet_on_sole(const FighterFoot *foot, Vec2 want, const BodyBuild *build) {
    const Vec2 toes = { cosf(foot->to_rad), sinf(foot->to_rad) };
    const Vec2 left = { -toes.y, toes.x }, off = vec2_sub(want, level(foot->to));
    const float ahead_m =
        clampf(vec2_dot(off, toes), -SOLE_BACK_M, PRESS_AHEAD * build->ball_ahead_m);
    const float left_m = clampf(vec2_dot(off, left), -SOLE_HALF_M, SOLE_HALF_M);
    return vec2_add(level(foot->to), vec2_add(vec2_scale(toes, ahead_m), vec2_scale(left, left_m)));
}

/* The soles that stand and all that lies between them. */
static Support support_of(const FighterFoot foot[SIDE_COUNT], const BodyBuild *build) {
    Vec2 at[4 * SIDE_COUNT];
    int32_t count = 0;
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        if (!fight_foot_stands(&foot[side])) {
            continue;
        }
        const Vec2 toes = { cosf(foot[side].to_rad), sinf(foot[side].to_rad) };
        for (int32_t i = 0; i < 4; i++) {
            const float ahead_m = i < 2 ? -SOLE_BACK_M : PRESS_AHEAD * build->ball_ahead_m;
            const float left_m = i % 2 ? SOLE_HALF_M : -SOLE_HALF_M;
            at[count++] = (Vec2){ foot[side].to.x + ahead_m * toes.x - left_m * toes.y,
                                  foot[side].to.y + ahead_m * toes.y + left_m * toes.x };
        }
    }
    Support support = { .count = 0 };
    for (int32_t a = 0; a < count; a++) { /* an edge has all the others to its left */
        for (int32_t b = 0; b < count; b++) {
            bool is_edge = a != b;
            for (int32_t c = 0; c < count && is_edge; c++) {
                is_edge = c == a || c == b || turns(at[a], at[b], at[c]) > -1e-7f;
            }
            if (is_edge && support.count < SUPPORT_EDGES) {
                support.from[support.count] = at[a];
                support.to[support.count++] = at[b];
            }
        }
    }
    return support;
}

static bool is_in(const Support *support, Vec2 at) {
    for (int32_t i = 0; i < support->count; i++) {
        if (turns(support->from[i], support->to[i], at) < -1e-6f) {
            return false;
        }
    }
    return support->count > 0;
}

static Vec2 nearest_in(const Support *support, Vec2 want) {
    if (is_in(support, want)) {
        return want;
    }
    Vec2 nearest = want;
    float nearest_m = INFINITY;
    for (int32_t i = 0; i < support->count; i++) {
        const Vec2 on = nearest_on(support->from[i], support->to[i], want);
        const float off_m = vec2_len(vec2_sub(on, want));
        if (off_m < nearest_m) {
            nearest_m = off_m;
            nearest = on;
        }
    }
    return nearest;
}

/* From a place inside towards `want` as far as it goes: weaker, but the same way. */
static Vec2 farthest_towards(const Support *support, Vec2 from, Vec2 want) {
    if (!is_in(support, from)) {
        return nearest_in(support, want);
    }
    float goes = 1;
    for (int32_t i = 0; i < support->count; i++) {
        const float here = turns(support->from[i], support->to[i], from);
        const float there = turns(support->from[i], support->to[i], want);
        goes = there < 0 ? fminf(goes, here / fmaxf(here - there, 1e-9f)) : goes;
    }
    return vec2_lerp(from, want, fmaxf(goes, 0));
}

/* above 0: c lies to the left of the way from a to b */
static float turns(Vec2 a, Vec2 b, Vec2 c) {
    return (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
}

static Vec2 nearest_on(Vec2 a, Vec2 b, Vec2 want) {
    const Vec2 way = vec2_sub(b, a);
    const float along = vec2_dot(vec2_sub(want, a), way) / fmaxf(vec2_dot(way, way), 1e-9f);
    return vec2_add(a, vec2_scale(way, clampf(along, 0, 1)));
}
