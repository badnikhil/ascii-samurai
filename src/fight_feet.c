#include "fight_feet.h"

#include "physics_constants.h"

/* The guard, in lengths of the leg (0.81 m for her) from under the hips: 0.45 m long and 0.2 m
 * across, with the hind foot turned out. Taste, by the guard of kendo, a little wider. */
#define AHEAD 0.278f
#define BESIDE 0.123f
#define HIND_FOOT_RAD 0.55f
#define HIND_HEEL_M 0.022f
#define STEP_FROM 0.075f /* so far from its place a foot steps there */
#define TURN_FROM 0.45f  /* rad */
#define SWING_CALM_S 0.30f
#define SWING_FAST_S 0.19f
#define CATCH_S 0.17f      /* a step to keep from falling */
#define CATCH_FROM_M 0.05f /* so far out from over his feet he falls */
#define LEAVES_CUT_MPS 0.30f
#define CATCH_BEYOND 0.35f /* the foot comes down a little farther than he falls */
#define LIFT_M 0.022f
#define LIFT_SHARE 0.07f /* of the way */
#define LONGEST 1.02f    /* from the other foot */
#define LOST 1.75f       /* thrown with some 3.6 m/s: from there on he goes down */
#define FROM_HIPS 0.60f
#define FOLLOWS_MPS 5.0f  /* a foot in the air goes after him */
#define SETS_DOWN_S 0.07f /* before that nobody knows where his hips will be */
#define HIND_BEARS 0.35f  /* so far behind him, in legs, the hind foot bears no more */
#define BEARS_ALONG_M 0.10f
#define BEARS_M 0.035f /* so far his weight may miss its goal */
#define KEEPS_LEAD 0.25f
#define GOES_FROM_MPS 0.05f
#define SHIFT_S 0.10f
#define STRIDES_FROM_MPS 0.75f
#define FASTEST_MPS 1.1f /* walking */
#define RUNS_FROM_MPS 1.6f
#define RUN_MPS 3.6f
#define RUN_STEP_S 0.27f
#define RUN_FLIGHT_S 0.05f /* the next foot leaves so long before this one lands */
#define RUN_FLIES_MOST_S 0.12f
#define PUSHED_OFF 0.72f  /* so far behind him his leg is stretched */
#define RUN_AHEAD_M 0.28f /* the foot meets the ground so much before the balance asks for it */
#define RUN_LEAST_M 0.22f
#define BRAKES_M 0.60f
#define LUNGE_BRAKES_M 0.30f
#define RUN_BRAKES_M 0.60f        /* one who comes in at a run */
#define BRAKES_CALM_FROM_MPS 1.2f /* on guard his weight sways so fast by itself */
#define BRAKES_FAST_FROM_MPS 0.2f
#define RUN_BRAKES 1.3f    /* against how he drives */
#define FOOT_MOST_MPS 9.5f /* a leg swings no faster */
#define HOLDS_MPS2 9.0f    /* straw soles on earth */
#define RUN_LONGEST 1.25f
#define RUN_BESIDE_M 0.08f
#define RUN_NARROW_M 0.01f /* one foot almost in the line of the other */
#define RUN_DRIVES_M 0.65f /* the leg pushes as if he stood so much farther back */
#define RUN_STEERS_S 0.60f
#define RUN_STEERS_MOST_M 0.20f
#define STRIDE_CALM_S 0.36f
#define STRIDE_FAST_S 0.26f
#define STRIDE_BESIDE_M 0.05f
#define STRIDE_AHEAD 0.45f
#define SHIFTS_CALM_PER_S 13.0f
#define SHIFTS_FAST_PER_S 26.0f
#define SOLE_BACK_M 0.03f
#define SOLE_HALF_M 0.03f
#define PRESS_AHEAD 0.8f /* of the way to the ball */
#define HEEL_UP_M 0.08f
#define HEEL_AHEAD_M 0.06f
#define REACHES 0.985f /* a leg is never quite straight */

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

#define SUPPORT_EDGES 12
typedef struct { /* where the ground can press, by its edges, anticlockwise */
    Vec2 from[SUPPORT_EDGES], to[SUPPORT_EDGES];
    int32_t count;
} Support;

static bool runs(const FeetWish *wish);
static bool is_pushed_out(const FeetWish *wish);
static FeetWish within_legs(const FeetWish *wish);
static void run(const Feet *f, Vec2 falls, FootPlan *plan);
static bool next_step(const Feet *f, Vec2 falls, FootPlan *plan);
static bool step_to_catch(const Feet *f, Vec2 falls, FootPlan *plan);
static bool step_of_guard(const Feet *f, Vec2 falls, FootPlan *plan);
static int32_t leading_foot(const Feet *f);
static bool goes_ahead(const FeetWish *wish);
static float runs_from_m(const Feet *f, float pace_m, float step_s);
static void stride(const Feet *f, Vec2 falls, FootPlan *plan);
static Vec2 press_between(const Feet *f, int32_t stands, Vec2 to, Vec2 falls, float in_s);
static Vec2 brakes(const FeetWish *wish);
static Vec2 weight_goal(const Feet *f, Vec2 stands, Vec2 lands, Vec2 way);
static void begin_step(const Feet *f, const FootPlan *plan);
static Vec2 guard_from(const Feet *f, int32_t side);
static float toes_of(const Feet *f, int32_t side);
static Vec2 on_own_side(const Feet *f, int32_t side, Vec2 to);
static Vec2 on_sole(const FighterFoot *foot, Vec2 want, const BodyBuild *build);
static Support support_of(const FighterFoot foot[SIDE_COUNT], const BodyBuild *build);
static bool is_in(const Support *support, Vec2 at);
static Vec2 nearest_in(const Support *support, Vec2 want);
static Vec2 farthest_towards(const Support *support, Vec2 from, Vec2 want);
static float turns(Vec2 a, Vec2 b, Vec2 c);
static Vec2 nearest_on(Vec2 a, Vec2 b, Vec2 want);
static Vec3 on_ground(const Terrain *terrain, Vec2 at);
static Vec2 level(Vec3 v);
static float omega_of(const BodyBuild *build);

/* the hind one of the guard */
static inline bool is_hind(int32_t side) {
    return side == SIDE_LEFT;
}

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

void fight_feet_step(FighterFoot foot[SIDE_COUNT], const FeetWish *wish, const BodyBuild *build,
                     const Terrain *terrain, float dt_s) {
    int32_t in_air = 0;
    float lands_s = 0;
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        if (foot[side].left_s > 0) {
            foot[side].left_s -= dt_s;
            if (foot[side].left_s <= 0) { /* down: from here on it is where it is */
                foot[side].left_s = foot[side].step_s = 0;
                foot[side].from = foot[side].to;
                foot[side].from_rad = foot[side].to_rad;
            }
        }
        if (foot[side].left_s > 0) {
            const bool may_stop = wish->cuts || vec2_len(wish->wanted_mps) < GOES_FROM_MPS;
            if (may_stop && foot[side].left_s < SETS_DOWN_S) {
                stays_in_reach(&foot[side], wish, build, terrain, dt_s);
            }
            in_air++;
        }
        lands_s = fmaxf(lands_s, foot[side].left_s);
    }
    /* off the ground he goes a moment before the other foot is down, or as his leg is stretched */
    float behind_m = 0;
    bool bears = true; /* one that comes down behind him, from a step back, cannot take him over */
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        const Vec2 off = vec2_sub(level(foot[side].to), level(wish->hips));
        if (fight_foot_stands(&foot[side])) {
            behind_m = vec2_len(off);
        } else {
            bears = vec2_dot(off, wish->wanted_mps) > 0;
        }
    }
    const float leg_m = build->thigh_m + build->shank_m;
    const float flight_s = behind_m > PUSHED_OFF * leg_m ? RUN_FLIES_MOST_S : RUN_FLIGHT_S;
    if (in_air > (runs(wish) && bears && lands_s <= flight_s)) {
        return;
    }
    const FeetWish slower = within_legs(wish);
    const Feet f = {
        foot, &slower, build, terrain, build->thigh_m + build->shank_m, omega_of(build)
    };
    const Vec2 falls = fight_feet_falls_to(&wish->hips, wish->hips_mps, build);
    const int32_t first = leading_foot(&f);
    foot[first].leads = true;
    foot[1 - first].leads = false;
    FootPlan plan;
    if (!next_step(&f, falls, &plan)) {
        return;
    }
    /* off the ground only when he will be between his feet as this one comes down */
    const Vec2 stands = level(foot[1 - plan.side].to);
    const Vec2 press = press_between(&f, 1 - plan.side, plan.to, falls, plan.step_s);
    const Vec2 lands =
        vec2_add(press, vec2_scale(vec2_sub(falls, press), expf(f.omega * plan.step_s)));
    const Vec2 goal = weight_goal(&f, stands, plan.to, slower.wanted_mps);
    const Vec2 way = vec2_norm(vec2_sub(plan.to, stands)), miss = vec2_sub(lands, goal);
    const float along_m = fabsf(vec2_dot(miss, way));
    const float beside_m = fabsf(miss.x * way.y - miss.y * way.x);
    if (plan.at_once || (along_m < BEARS_ALONG_M && beside_m < BEARS_M)) {
        if (!plan.at_once) { /* and it comes down where his weight will be */
            const Vec2 beside = vec2_sub(miss, vec2_scale(way, vec2_dot(miss, way)));
            plan.to = on_own_side(&f, plan.side, vec2_add(plan.to, vec2_scale(beside, 0.7f)));
        }
        begin_step(&f, &plan);
    }
}

/* the way he faces, faster than he walks */
static bool runs(const FeetWish *wish) {
    const Vec2 fwd = { cosf(wish->face_rad), sinf(wish->face_rad) };
    return !wish->cuts && vec2_dot(wish->wanted_mps, fwd) > RUNS_FROM_MPS;
}

static FeetWish within_legs(const FeetWish *wish) {
    FeetWish out = *wish;
    const float mps = vec2_len(wish->wanted_mps);
    const float most_mps = runs(wish) ? RUN_MPS : FASTEST_MPS;
    out.wanted_mps = vec2_scale(wish->wanted_mps, fminf(1, most_mps / fmaxf(mps, 1e-6f)));
    return out;
}

/* of his cut, backwards */
static bool is_pushed_out(const FeetWish *wish) {
    const Vec2 ahead = vec2_norm(vec2_sub(wish->cut_to, level(wish->hips)));
    return vec2_dot(wish->hips_mps, ahead) < -LEAVES_CUT_MPS;
}

static bool next_step(const Feet *f, Vec2 falls, FootPlan *plan) {
    const FeetWish *wish = f->wish;
    if (wish->cuts) {
        if (is_pushed_out(wish)) { /* he lets it be, and only catches himself */
            return step_to_catch(f, falls, plan);
        }
        const Vec2 hind = level(f->foot[SIDE_LEFT].to), off = vec2_sub(wish->cut_to, hind);
        const Vec2 lacks = vec2_sub(wish->cut_to, level(f->foot[SIDE_RIGHT].to));
        const float most_m = 0.98f * LONGEST * f->leg_m;
        const Vec2 went = vec2_sub(level(wish->hips), hind);
        const bool front_bears = vec2_dot(wish->hips_mps, vec2_norm(went)) > RUNS_FROM_MPS &&
                                 vec2_len(went) > HIND_BEARS * f->leg_m &&
                                 vec2_dot(went, vec2_sub(level(f->foot[SIDE_RIGHT].to), hind)) > 0;
        if (vec2_dot(wish->hips_mps, vec2_norm(off)) > RUNS_FROM_MPS &&
            (vec2_len(off) > most_m || front_bears) && vec2_len(lacks) > 0.05f &&
            vec2_dot(off, vec2_sub(level(f->foot[SIDE_RIGHT].to), hind)) > 0) {
            /* he runs in: the hind foot comes up first, or this one would have to go back */
            const Vec2 to = vec2_add(wish->cut_to, guard_from(f, SIDE_LEFT));
            *plan = (FootPlan){ SIDE_LEFT, to, SWING_FAST_S, true, false };
            return true;
        }
        const Vec2 to =
            vec2_add(hind, vec2_scale(off, fminf(1, most_m / fmaxf(vec2_len(off), 1e-6f))));
        if (vec2_len(vec2_sub(to, level(f->foot[SIDE_RIGHT].to))) > 0.12f) {
            *plan = (FootPlan){ SIDE_RIGHT, to, SWING_FAST_S, true, false };
            return true;
        }
    }
    if (runs(wish)) {
        run(f, falls, plan);
        return true;
    }
    if (!wish->cuts && goes_ahead(wish)) {
        const Vec2 out = vec2_sub(falls, fight_feet_press(f->foot, falls, f->build));
        if (vec2_len(out) < STRIDE_AHEAD * f->leg_m && vec2_dot(out, wish->wanted_mps) >= 0) {
            stride(f, falls, plan);
            return true;
        }
    }
    return step_to_catch(f, falls, plan) || step_of_guard(f, falls, plan);
}

/* He falls out from over his feet: the one he falls away from comes round to where he goes. */
static bool step_to_catch(const Feet *f, Vec2 falls, FootPlan *plan) {
    const Vec2 press = fight_feet_press(f->foot, falls, f->build), out = vec2_sub(falls, press);
    if (vec2_len(out) < CATCH_FROM_M) {
        return false;
    }
    /* he has gone on by the time that foot is down */
    const float goes_on = expf(f->omega * CATCH_S) + CATCH_BEYOND;
    const Vec2 there = vec2_add(press, vec2_scale(out, goes_on));
    const float left_m = vec2_len(vec2_sub(there, level(f->foot[SIDE_LEFT].to)));
    const float right_m = vec2_len(vec2_sub(there, level(f->foot[SIDE_RIGHT].to)));
    const int32_t side = left_m > right_m ? SIDE_LEFT : SIDE_RIGHT;
    /* thrown to a side he crosses over, clear of the leg that stands */
    const Vec2 fwd = { cosf(f->wish->face_rad), sinf(f->wish->face_rad) };
    const Vec2 other = level(f->foot[1 - side].to), off = vec2_sub(there, other);
    const float clear = fmaxf(2 * BESIDE * f->leg_m / fmaxf(vec2_len(off), 1e-6f), 1);
    const bool crosses = fabsf(vec2_dot(out, fwd)) < 0.8f * vec2_len(out);
    *plan =
        (FootPlan){ side,
                    crosses ? vec2_add(other, vec2_scale(off, clear)) : on_own_side(f, side, there),
                    CATCH_S, true, false };
    return true;
}

/* Aside the foot of that side, else the front one ahead and the hind one back; in between the one
 * he has chosen before, or he would change his mind with every shift of his weight. */
static int32_t leading_foot(const Feet *f) {
    const Vec2 fwd = { cosf(f->wish->face_rad), sinf(f->wish->face_rad) };
    const Vec2 way = vec2_norm(f->wish->wanted_mps);
    const float ahead = vec2_dot(way, fwd), aside = way.y * fwd.x - way.x * fwd.y;
    const float right = ahead - 1.6f * aside;
    const float kept = f->foot[SIDE_RIGHT].leads ? KEEPS_LEAD : -KEEPS_LEAD;
    return right + kept > 0 ? SIDE_RIGHT : SIDE_LEFT;
}

/* faster than a guard can shuffle, and the way he faces */
static bool goes_ahead(const FeetWish *wish) {
    const Vec2 fwd = { cosf(wish->face_rad), sinf(wish->face_rad) };
    const float ahead_mps = vec2_dot(wish->wanted_mps, fwd);
    return ahead_mps > STRIDES_FROM_MPS && ahead_mps > 0.8f * vec2_len(wish->wanted_mps);
}

/* The hind leg comes through to where it catches just so much of him that he goes on as fast as he
 * wants: a weight that is b ahead of the foot at each landing goes L = b (e^(omega T) - 1) a step.
 */
static void run(const Feet *f, Vec2 falls, FootPlan *plan) {
    const Vec2 go = f->wish->wanted_mps, way = vec2_norm(go), left = { -way.y, way.x };
    const Vec2 apart = vec2_sub(level(f->foot[SIDE_RIGHT].to), level(f->foot[SIDE_LEFT].to));
    int32_t side = vec2_dot(apart, way) > 0 ? SIDE_LEFT : SIDE_RIGHT;
    if (!fight_foot_stands(&f->foot[side])) {
        side = 1 - side;
    }
    const float grows = expf(f->omega * RUN_STEP_S), out = side_sign(side);
    const float beat_s = RUN_STEP_S - RUN_FLIGHT_S;
    const float behind_m = vec2_len(go) * beat_s / (expf(f->omega * beat_s) - 1);
    const Vec2 other = level(f->foot[1 - side].to), off = vec2_sub(falls, other);
    const float lacks = vec2_len(go) - vec2_dot(f->wish->hips_mps, way);
    const float drives_m = RUN_DRIVES_M * clampf(2 * lacks, -RUN_BRAKES, 1);
    const float lands_m = vec2_dot(off, way) * grows + drives_m * (grows - 1);
    /* too fast he sets it farther out, and that brakes */
    const float over_mps = vec2_dot(f->wish->hips_mps, way) - vec2_len(go);
    const float pace_m = clampf(lands_m - behind_m + RUN_AHEAD_M + 0.10f * fmaxf(over_mps, 0),
                                RUN_LEAST_M, RUN_LONGEST * f->leg_m);
    const float beside_m = out * clampf(out * vec2_dot(off, left) * grows + RUN_BESIDE_M,
                                        RUN_NARROW_M, 0.6f * f->leg_m);
    *plan = (FootPlan){ .side = side,
                        .to = vec2_add(
                            other, vec2_add(vec2_scale(way, pace_m), vec2_scale(left, beside_m))),
                        .step_s = RUN_STEP_S,
                        .at_once = lands_m > RUN_LEAST_M,
                        .strides = true };
}

/* So far ahead of the foot that stays his weight must be to reach the next one in time, when he
 * presses on that heel. */
static float runs_from_m(const Feet *f, float pace_m, float step_s) {
    return (pace_m + SOLE_BACK_M) * expf(-f->omega * step_s) - SOLE_BACK_M;
}

/* The foot that is behind passes the other one as soon as his weight is over that. */
static void stride(const Feet *f, Vec2 falls, FootPlan *plan) {
    const Vec2 go = f->wish->wanted_mps, way = vec2_norm(go);
    const Vec2 apart = vec2_sub(level(f->foot[SIDE_RIGHT].to), level(f->foot[SIDE_LEFT].to));
    const int32_t side = vec2_dot(apart, way) > 0 ? SIDE_LEFT : SIDE_RIGHT;
    const Vec2 other = level(f->foot[1 - side].to);
    const float step_s = lerpf(STRIDE_CALM_S, STRIDE_FAST_S, clampf(f->wish->hurry, 0, 1));
    const float pace_m = fminf(vec2_len(go) * (step_s + 0.06f), 0.95f * f->leg_m);
    const float ahead_m = vec2_dot(vec2_sub(falls, other), way);
    /* to a side it comes down just outside of where his weight will be by then */
    const Vec2 left = { -way.y, way.x }, press = on_sole(&f->foot[1 - side], falls, f->build);
    const float grows = expf(f->omega * step_s), out = side_sign(side);
    const float lands_m =
        vec2_dot(vec2_sub(press, other), left) + grows * vec2_dot(vec2_sub(falls, press), left);
    const float beside_m =
        out * clampf(out * lands_m + STRIDE_BESIDE_M, BESIDE * f->leg_m, 0.5f * f->leg_m);
    const Vec2 to = vec2_add(other, vec2_add(vec2_scale(way, pace_m), vec2_scale(left, beside_m)));
    *plan = (FootPlan){ .side = side,
                        .to = to,
                        .step_s = step_s,
                        .at_once = ahead_m > runs_from_m(f, pace_m, step_s),
                        .strides = true };
}

/* On guard: the foot on the side he goes to steps out, the other comes after into the guard. */
static bool step_of_guard(const Feet *f, Vec2 falls, FootPlan *plan) {
    const FeetWish *wish = f->wish;
    const Vec2 go = wish->wanted_mps, left = level(f->foot[SIDE_LEFT].to),
               right = level(f->foot[SIDE_RIGHT].to), apart = vec2_sub(right, left);
    const float step_s = lerpf(SWING_CALM_S, SWING_FAST_S, clampf(wish->hurry, 0, 1));
    const bool goes = vec2_len(go) > GOES_FROM_MPS;
    const int32_t first = leading_foot(f);
    const Vec2 lacks = vec2_sub(guard_from(f, SIDE_RIGHT), apart);
    const float turned_left =
        fabsf(remainderf(toes_of(f, SIDE_LEFT) - f->foot[SIDE_LEFT].to_rad, TAU_F));
    const float turned_right =
        fabsf(remainderf(toes_of(f, SIDE_RIGHT) - f->foot[SIDE_RIGHT].to_rad, TAU_F));
    const float turned = fmaxf(turned_left, turned_right);
    if (vec2_len(lacks) / (STEP_FROM * f->leg_m) + turned / TURN_FROM > 1) {
        /* the one whose way there is his way too, else the one that bears less */
        const bool on_right = vec2_len(vec2_sub(falls, right)) < vec2_len(vec2_sub(falls, left));
        /* `lacks` is the right one's way into the guard, the left one's is the opposite */
        const int32_t onward = vec2_dot(lacks, go) > 0 ? SIDE_RIGHT : SIDE_LEFT;
        int32_t side = goes ? onward : on_right ? SIDE_LEFT : SIDE_RIGHT;
        if (turned > 0.5f * TURN_FROM && !goes) { /* or the one that points most astray */
            side = turned_left > turned_right ? SIDE_LEFT : SIDE_RIGHT;
        }
        if (wish->cuts) {
            side = SIDE_LEFT;
        }
        /* Whoever goes somewhere sets no foot twice: his weight may push it out of the guard each
         * time, and he would tread on the spot. */
        if (!goes || wish->cuts || !f->foot[side].went_last) {
            const Vec2 other = level(f->foot[1 - side].to);
            *plan = (FootPlan){ side, vec2_add(other, guard_from(f, side)), step_s, false, false };
            return true;
        }
    }
    if (!goes || wish->cuts) {
        return false;
    }
    /* both feet once, and the weight over each before: so long takes a whole pace */
    const float pace_m = clampf(vec2_len(go) * 2 * (step_s + SHIFT_S), 0.10f, 0.55f * f->leg_m);
    const Vec2 from = vec2_add(level(f->foot[1 - first].to), guard_from(f, first));
    const Vec2 to = vec2_add(from, vec2_scale(vec2_norm(go), pace_m));
    *plan = (FootPlan){ first, on_own_side(f, first, to), step_s, false, false };
    return true;
}

/* where his weight should be when that foot is down: half way, or farther if he goes on */
static Vec2 weight_goal(const Feet *f, Vec2 stands, Vec2 lands, Vec2 way) {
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
static Vec2 press_between(const Feet *f, int32_t stands, Vec2 to, Vec2 falls, float in_s) {
    const Vec2 goal = weight_goal(f, level(f->foot[stands].to), to, f->wish->wanted_mps);
    const float grows = expf(f->omega * fmaxf(in_s, 0.02f));
    const Vec2 press = vec2_scale(vec2_sub(vec2_scale(falls, grows), goal), 1 / (grows - 1));
    return on_sole(&f->foot[stands], press, f->build);
}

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
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        if (!fight_foot_stands(&foot[side])) {
            const Vec2 press =
                press_between(&f, 1 - side, level(foot[side].to), falls, foot[side].left_s);
            return vec2_add(press, brakes(wish));
        }
    }
    const Vec2 left = level(foot[SIDE_LEFT].to), right = level(foot[SIDE_RIGHT].to);
    Vec2 goal = weight_goal(&f, left, right, (Vec2){ 0, 0 });
    FootPlan plan;
    if (next_step(&f, falls, &plan)) { /* over the foot that stays, as far as that will take */
        const Vec2 stands = level(foot[1 - plan.side].to);
        const Vec2 lands = weight_goal(&f, stands, plan.to, slower.wanted_mps);
        const Vec2 sole = on_sole(&foot[1 - plan.side], falls, build);
        const float share = expf(-f.omega * plan.step_s);
        goal = vec2_add(sole, vec2_scale(vec2_sub(lands, sole), share));
        if (plan.strides) {
            const Vec2 way = vec2_sub(plan.to, stands);
            const float from_m = runs_from_m(&f, vec2_len(way), plan.step_s) + 0.05f;
            goal = vec2_add(stands, vec2_scale(vec2_norm(way), from_m));
        }
    }
    const float shifts_per_s =
        lerpf(SHIFTS_CALM_PER_S, SHIFTS_FAST_PER_S, clampf(wish->hurry, 0, 1));
    Vec2 speed = vec2_scale(vec2_sub(goal, falls), shifts_per_s);
    if (vec2_dot(vec2_sub(goal, falls), slower.wanted_mps) > 0) {
        speed = vec2_add(speed, slower.wanted_mps);
    }
    const Vec2 press = vec2_sub(falls, vec2_scale(speed, 1 / f.omega));
    const Support support = support_of(foot, build);
    return vec2_add(farthest_towards(&support, falls, press), brakes(wish));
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

Vec2 fight_feet_push(Vec3 hips, Vec2 press, const BodyBuild *build) {
    const float omega = omega_of(build);
    const Vec2 push = vec2_scale(vec2_sub(level(hips), press), omega * omega);
    return vec2_scale(push, fminf(1, HOLDS_MPS2 / fmaxf(vec2_len(push), 1e-6f)));
}

static void begin_step(const Feet *f, const FootPlan *plan) {
    const Vec2 other = level(f->foot[1 - plan->side].to), off = vec2_sub(plan->to, other);
    const float longest = runs(f->wish) ? RUN_LONGEST : LONGEST;
    const float shorter = fminf(1, longest * f->leg_m / fmaxf(vec2_len(off), 1e-6f));
    Vec2 to = vec2_add(other, vec2_scale(off, shorter));
    /* and not farther from where the hips will be than he can sink into the step */
    const Vec2 hips = level(f->wish->hips);
    const Vec2 falls = fight_feet_falls_to(&f->wish->hips, f->wish->hips_mps, f->build);
    const Vec2 press = press_between(f, 1 - plan->side, to, falls, plan->step_s);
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

Vec2 fight_feet_press(const FighterFoot foot[SIDE_COUNT], Vec2 want, const BodyBuild *build) {
    const Support support = support_of(foot, build);
    return nearest_in(&support, want);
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

Vec2 fight_feet_falls_to(const Vec3 *hips, Vec2 hips_mps, const BodyBuild *build) {
    return vec2_add(level(*hips), vec2_scale(hips_mps, 1 / omega_of(build)));
}

bool fight_feet_are_lost(const FighterFoot foot[SIDE_COUNT], const FeetWish *wish,
                         const BodyBuild *build) {
    const Vec2 falls = fight_feet_falls_to(&wish->hips, wish->hips_mps, build);
    const float leg_m = build->thigh_m + build->shank_m;
    /* one who runs falls all the time, and catches himself with each step */
    const float most = runs(wish) ? 2 * LOST : LOST;
    return vec2_len(vec2_sub(falls, fight_feet_press(foot, falls, build))) > most * leg_m;
}

/* from the other foot to this one, on guard */
static Vec2 guard_from(const Feet *f, int32_t side) {
    const Vec2 fwd = { cosf(f->wish->face_rad), sinf(f->wish->face_rad) };
    const float ahead_m = (is_hind(side) ? -2 : 2) * AHEAD * f->leg_m;
    const float left_m = side_sign(side) * 2 * BESIDE * f->leg_m;
    return (Vec2){ ahead_m * fwd.x - left_m * fwd.y, ahead_m * fwd.y + left_m * fwd.x };
}

static float toes_of(const Feet *f, int32_t side) {
    return f->wish->face_rad + (is_hind(side) ? side_sign(side) * HIND_FOOT_RAD : 0);
}

/* one leg does not go through the other: not nearer to its line than half the guard is wide */
static Vec2 on_own_side(const Feet *f, int32_t side, Vec2 to) {
    const Vec2 left = { -sinf(f->wish->face_rad), cosf(f->wish->face_rad) };
    const float out_m = side_sign(side) * vec2_dot(vec2_sub(to, level(f->foot[1 - side].to)), left);
    const float lacks_m = fmaxf(BESIDE * f->leg_m - out_m, 0);
    return vec2_add(to, vec2_scale(left, side_sign(side) * lacks_m));
}

static Vec2 on_sole(const FighterFoot *foot, Vec2 want, const BodyBuild *build) {
    const Vec2 toes = { cosf(foot->to_rad), sinf(foot->to_rad) };
    const Vec2 left = { -toes.y, toes.x }, off = vec2_sub(want, level(foot->to));
    const float ahead_m =
        clampf(vec2_dot(off, toes), -SOLE_BACK_M, PRESS_AHEAD * build->ball_ahead_m);
    const float left_m = clampf(vec2_dot(off, left), -SOLE_HALF_M, SOLE_HALF_M);
    return vec2_add(level(foot->to), vec2_add(vec2_scale(toes, ahead_m), vec2_scale(left, left_m)));
}

static Vec3 on_ground(const Terrain *terrain, Vec2 at) {
    return (Vec3){ at.x, at.y, terrain_height(terrain, at.x, at.y) };
}

static Vec2 level(Vec3 v) {
    return (Vec2){ v.x, v.y };
}

static float omega_of(const BodyBuild *build) {
    return sqrtf(GRAVITY_MPS2 / (0.95f * build->hip_m));
}
