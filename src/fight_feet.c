#include "fight_feet_parts.h"

#define HIND_HEEL_M 0.022f
#define LIFT_M 0.022f
#define LIFT_SHARE 0.07f /* of the way */
#define LOST 1.75f       /* thrown with some 3.6 m/s: from there on he goes down */
#define FROM_HIPS 0.60f
#define FOLLOWS_MPS 5.0f  /* a foot in the air goes after him */
#define SETS_DOWN_S 0.07f /* before that nobody knows where his hips will be */
#define BEARS_ALONG_M 0.10f
#define BEARS_M 0.035f /* so far his weight may miss its goal */
#define RUN_FLIES_MOST_S 0.12f
#define PUSHED_OFF 0.72f   /* so far behind him his leg is stretched */
#define FOOT_MOST_MPS 9.5f /* a leg swings no faster */
#define HEEL_UP_M 0.08f
#define HEEL_AHEAD_M 0.06f
#define REACHES 0.985f /* a leg is never quite straight */
#define FOLLOWS_MISS 0.7f

static void goes_on(FighterFoot *foot, const FeetWish *wish, const BodyBuild *build,
                    const Terrain *terrain, float dt_s);
static void stays_in_reach(FighterFoot *foot, const FeetWish *wish, const BodyBuild *build,
                           const Terrain *terrain, float dt_s);
static bool one_may_leave(const FighterFoot foot[SIDE_COUNT], const FeetWish *wish,
                          const BodyBuild *build);
static bool other_bears(const Feet *f, Vec2 falls, FootPlan *plan);
static void begin_step(const Feet *f, const FootPlan *plan);

void fight_feet_begin(FighterFoot foot[SIDE_COUNT], const BodyBuild *build, const Terrain *terrain,
                      Vec2 at, float face_rad) {
    const FeetWish wish = { .face_rad = face_rad };
    const Feet f = { foot, &wish, build, terrain, build->thigh_m + build->shank_m, 0 };
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        const Vec3 place =
            on_ground(terrain, vec2_sub(at, vec2_scale(guard_from(&f, 1 - side), 0.5f)));
        const float toes_rad = toes_of(&f, side);
        foot[side] =
            (FighterFoot){ place, place, toes_rad, toes_rad, 0, 0, false, side == SIDE_RIGHT };
    }
}

void fight_feet_step(FighterFoot foot[SIDE_COUNT], const FeetWish *wish, const BodyBuild *build,
                     const Terrain *terrain, float dt_s) {
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        if (foot[side].left_s > 0) {
            goes_on(&foot[side], wish, build, terrain, dt_s);
        }
    }
    if (!one_may_leave(foot, wish, build)) {
        return;
    }
    const FeetWish slower = within_legs(wish);
    const Feet f = {
        foot, &slower, build, terrain, build->thigh_m + build->shank_m, omega_of(build)
    };
    const Vec2 falls = fight_feet_falls_to(&wish->hips, wish->hips_mps, build);
    const int32_t first = feet_leading(&f);
    foot[first].leads = true;
    foot[1 - first].leads = false;
    FootPlan plan;
    if (feet_next_step(&f, falls, &plan) && (plan.at_once || other_bears(&f, falls, &plan))) {
        begin_step(&f, &plan);
    }
}

/* a foot in the air */
static void goes_on(FighterFoot *foot, const FeetWish *wish, const BodyBuild *build,
                    const Terrain *terrain, float dt_s) {
    foot->left_s -= dt_s;
    if (foot->left_s <= 0) { /* down: from here on it is where it is */
        foot->left_s = foot->step_s = 0;
        foot->from = foot->to;
        foot->from_rad = foot->to_rad;
        return;
    }
    const bool may_stop = wish->cuts || vec2_len(wish->wanted_mps) < GOES_FROM_MPS;
    if (may_stop && foot->left_s < SETS_DOWN_S) {
        stays_in_reach(foot, wish, build, terrain, dt_s);
    }
}

/* It was sent where he would have been: who is stopped on the way sets it down nearer, or the leg
 * would draw his hips down to it. */
static void stays_in_reach(FighterFoot *foot, const FeetWish *wish, const BodyBuild *build,
                           const Terrain *terrain, float dt_s) {
    const Vec2 then = vec2_add(level(wish->hips), vec2_scale(wish->hips_mps, foot->left_s));
    const Vec2 off = vec2_sub(level(foot->to), then);
    const float out_m = vec2_len(off) - FROM_HIPS * (build->thigh_m + build->shank_m);
    if (out_m > 0) {
        const float back_m = fminf(out_m, FOLLOWS_MPS * dt_s);
        foot->to =
            on_ground(terrain, vec2_sub(level(foot->to), vec2_scale(vec2_norm(off), back_m)));
    }
}

/* the ground: when both stand, or in a run a moment before the other is down, sooner as his leg is
 * stretched. One that comes down behind him, from a step back, cannot take him over. */
static bool one_may_leave(const FighterFoot foot[SIDE_COUNT], const FeetWish *wish,
                          const BodyBuild *build) {
    int32_t in_air = 0;
    float lands_s = 0, behind_m = 0;
    bool bears = true;
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        const Vec2 off = vec2_sub(level(foot[side].to), level(wish->hips));
        if (fight_foot_stands(&foot[side])) {
            behind_m = vec2_len(off);
        } else {
            in_air++;
            lands_s = fmaxf(lands_s, foot[side].left_s);
            bears = vec2_dot(off, wish->wanted_mps) > 0;
        }
    }
    const float leg_m = build->thigh_m + build->shank_m;
    const float flight_s = behind_m > PUSHED_OFF * leg_m ? RUN_FLIES_MOST_S : RUN_FLIGHT_S;
    return in_air <= (runs(wish) && bears && lands_s <= flight_s);
}

/* Off the ground only when he will be between his feet as this one comes down; and that is where
 * his weight will be, so the plan is put right to a side. */
static bool other_bears(const Feet *f, Vec2 falls, FootPlan *plan) {
    const Vec2 stands = level(f->foot[1 - plan->side].to);
    const Vec2 press = feet_press_between(f, 1 - plan->side, plan->to, falls, plan->step_s);
    const Vec2 lands =
        vec2_add(press, vec2_scale(vec2_sub(falls, press), expf(f->omega * plan->step_s)));
    const Vec2 goal = feet_weight_goal(f, stands, plan->to, f->wish->wanted_mps);
    const Vec2 way = vec2_norm(vec2_sub(plan->to, stands)), miss = vec2_sub(lands, goal);
    const float along_m = fabsf(vec2_dot(miss, way));
    const float beside_m = fabsf(miss.x * way.y - miss.y * way.x);
    if (along_m >= BEARS_ALONG_M || beside_m >= BEARS_M) {
        return false;
    }
    const Vec2 beside = vec2_sub(miss, vec2_scale(way, vec2_dot(miss, way)));
    plan->to = on_own_side(f, plan->side, vec2_add(plan->to, vec2_scale(beside, FOLLOWS_MISS)));
    return true;
}

static void begin_step(const Feet *f, const FootPlan *plan) {
    const Vec2 other = level(f->foot[1 - plan->side].to), off = vec2_sub(plan->to, other);
    const float longest = runs(f->wish) ? RUN_LONGEST : LONGEST;
    const float shorter = fminf(1, longest * f->leg_m / fmaxf(vec2_len(off), 1e-6f));
    Vec2 to = vec2_add(other, vec2_scale(off, shorter));
    /* and not farther from where the hips will be than he can sink into the step */
    const Vec2 hips = level(f->wish->hips);
    const Vec2 falls = fight_feet_falls_to(&f->wish->hips, f->wish->hips_mps, f->build);
    const Vec2 press = feet_press_between(f, 1 - plan->side, to, falls, plan->step_s);
    const float swings = f->omega * plan->step_s;
    const Vec2 then =
        vec2_add(press, vec2_add(vec2_scale(vec2_sub(hips, press), coshf(swings)),
                                 vec2_scale(f->wish->hips_mps, sinhf(swings) / f->omega)));
    for (int32_t i = 0; i < 12 && vec2_len(vec2_sub(to, then)) > FROM_HIPS * f->leg_m; i++) {
        to = vec2_lerp(to, other, 0.08f);
    }
    FighterFoot *foot = &f->foot[plan->side];
    const float way_m = vec2_len(vec2_sub(to, level(foot->to)));
    foot->to = on_ground(f->terrain, to);
    foot->to_rad = toes_of(f, plan->side);
    /* in a run the other leg cannot wait for it */
    const float least_s = runs(f->wish) ? 0 : 1.5f * way_m / FOOT_MOST_MPS;
    foot->step_s = foot->left_s = fmaxf(plan->step_s, least_s);
    f->foot[plan->side].went_last = true;
    f->foot[1 - plan->side].went_last = false;
}

StanceFoot fight_foot_now(const FighterFoot *foot, int32_t side) {
    const float light_m = is_hind(side) ? HIND_HEEL_M : 0;
    if (fight_foot_stands(foot)) {
        return (StanceFoot){ foot->to, foot->to_rad, light_m };
    }
    const float t = clampf(1 - foot->left_s / foot->step_s, 0, 1), up = 4 * t * (1 - t);
    const float share = t * t * (3 - 2 * t); /* at most 1.5 times its mean speed */
    const Vec3 way = vec3_sub(foot->to, foot->from);
    Vec3 at = vec3_add(foot->from, vec3_scale(way, share));
    at.z += up * (LIFT_M + LIFT_SHARE * vec3_len(way));
    const float turn = remainderf(foot->to_rad - foot->from_rad, TAU_F);
    /* the heel leaves the ground first and comes down last */
    return (StanceFoot){ at, foot->from_rad + share * turn, light_m + 0.05f * up * (1 - t) };
}

float fight_foot_lets_m(Vec2 off, Vec2 fwd, const BodyBuild *build) {
    const float leg_m = REACHES * (build->thigh_m + build->shank_m);
    const float behind = clampf(-vec2_dot(off, fwd) / 0.15f, 0, 1);
    const float far_m = fmaxf(vec2_len(off) - behind * HEEL_AHEAD_M, 0);
    return build->ankle_m + behind * HEEL_UP_M + sqrtf(fmaxf(leg_m * leg_m - far_m * far_m, 0.04f));
}

Vec2 fight_feet_hold(const FighterFoot foot[SIDE_COUNT], Vec2 hips, float hips_z, float face_rad,
                     const BodyBuild *build) {
    const float leg_m = REACHES * (build->thigh_m + build->shank_m);
    const Vec2 fwd = { cosf(face_rad), sinf(face_rad) };
    for (int32_t round = 0; round < 6; round++) {
        for (int32_t side = 0; side < SIDE_COUNT; side++) {
            if (!fight_foot_stands(&foot[side])) {
                continue;
            }
            const Vec2 at = level(foot[side].to), off = vec2_sub(hips, at);
            const float behind = clampf(vec2_dot(off, fwd) / 0.15f, 0, 1);
            const float up_m = hips_z - foot[side].to.z - build->ankle_m - behind * HEEL_UP_M;
            const float most_m = build->half_hips_m + behind * HEEL_AHEAD_M +
                                 sqrtf(fmaxf(leg_m * leg_m - up_m * up_m, 0.0025f));
            hips = vec2_add(at, vec2_scale(off, fminf(1, most_m / fmaxf(vec2_len(off), 1e-6f))));
        }
    }
    return hips;
}

bool fight_feet_are_lost(const FighterFoot foot[SIDE_COUNT], const FeetWish *wish,
                         const BodyBuild *build) {
    const Vec2 falls = fight_feet_falls_to(&wish->hips, wish->hips_mps, build);
    const float leg_m = build->thigh_m + build->shank_m;
    /* one who runs falls all the time, and catches himself with each step */
    const float most = runs(wish) ? 2 * LOST : LOST;
    return vec2_len(vec2_sub(falls, fight_feet_press(foot, falls, build))) > most * leg_m;
}
