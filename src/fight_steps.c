/* fight_steps: which foot goes next, and where to: in a cut, a run, a stride, to keep from falling,
 * or round the guard. */
#include "fight_feet_parts.h"

#define STEP_FROM 0.075f /* so far from its place a foot steps there */
#define TURN_FROM 0.45f  /* rad */
#define SWING_CALM_S 0.30f
#define SWING_FAST_S 0.19f
#define CATCH_S 0.17f      /* a step to keep from falling */
#define CATCH_FROM_M 0.05f /* so far out from over his feet he falls */
#define LEAVES_CUT_MPS 0.30f
#define CATCH_BEYOND 0.35f /* the foot comes down a little farther than he falls */
#define HIND_BEARS 0.35f   /* so far behind him, in legs, the hind foot bears no more */
#define KEEPS_LEAD 0.25f
#define SHIFT_S 0.10f
#define RUN_STEP_S 0.27f
#define RUN_AHEAD_M 0.28f /* the foot meets the ground so much before the balance asks for it */
#define RUN_LEAST_M 0.22f
#define RUN_BESIDE_M 0.08f
#define RUN_NARROW_M 0.01f /* one foot almost in the line of the other */
#define STRIDE_CALM_S 0.36f
#define STRIDE_FAST_S 0.26f
#define STRIDE_BESIDE_M 0.05f
#define STRIDE_AHEAD 0.45f
#define CUT_LONGEST 0.98f
#define CUT_THERE_M 0.05f /* the front foot is there already */
#define CUT_STEP_M 0.12f  /* less is no step */

static bool is_pushed_out(const FeetWish *wish);
static bool step_of_cut(const Feet *f, FootPlan *plan);
static void run(const Feet *f, Vec2 falls, FootPlan *plan);
static void stride(const Feet *f, Vec2 falls, FootPlan *plan);
static bool step_to_catch(const Feet *f, Vec2 falls, FootPlan *plan);
static bool step_of_guard(const Feet *f, Vec2 falls, FootPlan *plan);
static bool step_into_guard(const Feet *f, Vec2 falls, float step_s, FootPlan *plan);
static float points_astray(const Feet *f, int32_t side);

bool feet_next_step(const Feet *f, Vec2 falls, FootPlan *plan) {
    const FeetWish *wish = f->wish;
    if (wish->cuts) {
        if (is_pushed_out(wish)) { /* he lets it be, and only catches himself */
            return step_to_catch(f, falls, plan);
        }
        if (step_of_cut(f, plan)) {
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

/* of his cut, backwards */
static bool is_pushed_out(const FeetWish *wish) {
    const Vec2 ahead = vec2_norm(vec2_sub(wish->cut_to, level(wish->hips)));
    return vec2_dot(wish->hips_mps, ahead) < -LEAVES_CUT_MPS;
}

/* The front foot goes to where the cut is; in a run the hind one first if this one bears him or
 * would have to go back. */
static bool step_of_cut(const Feet *f, FootPlan *plan) {
    const FeetWish *wish = f->wish;
    const Vec2 hind = level(f->foot[SIDE_LEFT].to), front = level(f->foot[SIDE_RIGHT].to);
    const Vec2 off = vec2_sub(wish->cut_to, hind), went = vec2_sub(level(wish->hips), hind);
    const Vec2 apart = vec2_sub(front, hind);
    const float most_m = CUT_LONGEST * LONGEST * f->leg_m;
    const bool front_bears = vec2_dot(wish->hips_mps, vec2_norm(went)) > RUNS_FROM_MPS &&
                             vec2_len(went) > HIND_BEARS * f->leg_m && vec2_dot(went, apart) > 0;
    const bool runs_in = vec2_dot(wish->hips_mps, vec2_norm(off)) > RUNS_FROM_MPS &&
                         vec2_len(vec2_sub(wish->cut_to, front)) > CUT_THERE_M &&
                         vec2_dot(off, apart) > 0;
    if (runs_in && (vec2_len(off) > most_m || front_bears)) {
        const Vec2 to = vec2_add(wish->cut_to, guard_from(f, SIDE_LEFT));
        *plan = (FootPlan){ SIDE_LEFT, to, SWING_FAST_S, true, false };
        return true;
    }
    const Vec2 to = vec2_add(hind, vec2_scale(off, fminf(1, most_m / fmaxf(vec2_len(off), 1e-6f))));
    *plan = (FootPlan){ SIDE_RIGHT, to, SWING_FAST_S, true, false };
    return vec2_len(vec2_sub(to, front)) > CUT_STEP_M;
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
    const Vec2 left = { -way.y, way.x }, press = feet_on_sole(&f->foot[1 - side], falls, f->build);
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
int32_t feet_leading(const Feet *f) {
    const Vec2 fwd = { cosf(f->wish->face_rad), sinf(f->wish->face_rad) };
    const Vec2 way = vec2_norm(f->wish->wanted_mps);
    const float ahead = vec2_dot(way, fwd), aside = way.y * fwd.x - way.x * fwd.y;
    const float right = ahead - 1.6f * aside;
    const float kept = f->foot[SIDE_RIGHT].leads ? KEEPS_LEAD : -KEEPS_LEAD;
    return right + kept > 0 ? SIDE_RIGHT : SIDE_LEFT;
}

/* On guard: the foot on the side he goes to steps out, the other comes after into the guard. */
static bool step_of_guard(const Feet *f, Vec2 falls, FootPlan *plan) {
    const FeetWish *wish = f->wish;
    const Vec2 go = wish->wanted_mps;
    const float step_s = lerpf(SWING_CALM_S, SWING_FAST_S, clampf(wish->hurry, 0, 1));
    const bool goes = vec2_len(go) > GOES_FROM_MPS;
    if (step_into_guard(f, falls, step_s, plan)) {
        return true;
    }
    if (!goes || wish->cuts) {
        return false;
    }
    const int32_t first = feet_leading(f);
    /* both feet once, and the weight over each before: so long takes a whole pace */
    const float pace_m = clampf(vec2_len(go) * 2 * (step_s + SHIFT_S), 0.10f, 0.55f * f->leg_m);
    const Vec2 from = vec2_add(level(f->foot[1 - first].to), guard_from(f, first));
    const Vec2 to = vec2_add(from, vec2_scale(vec2_norm(go), pace_m));
    *plan = (FootPlan){ first, on_own_side(f, first, to), step_s, false, false };
    return true;
}

static bool step_into_guard(const Feet *f, Vec2 falls, float step_s, FootPlan *plan) {
    const FeetWish *wish = f->wish;
    const Vec2 go = wish->wanted_mps, left = level(f->foot[SIDE_LEFT].to),
               right = level(f->foot[SIDE_RIGHT].to);
    const bool goes = vec2_len(go) > GOES_FROM_MPS;
    const Vec2 lacks = vec2_sub(guard_from(f, SIDE_RIGHT), vec2_sub(right, left));
    const float turned_left = points_astray(f, SIDE_LEFT),
                turned_right = points_astray(f, SIDE_RIGHT);
    const float turned = fmaxf(turned_left, turned_right);
    if (vec2_len(lacks) / (STEP_FROM * f->leg_m) + turned / TURN_FROM <= 1) {
        return false;
    }
    int32_t side;
    if (wish->cuts) {
        side = SIDE_LEFT;
    } else if (goes) { /* the one whose way there is his way too: `lacks` is the right one's */
        side = vec2_dot(lacks, go) > 0 ? SIDE_RIGHT : SIDE_LEFT;
    } else if (turned > 0.5f * TURN_FROM) { /* the one that points most astray */
        side = turned_left > turned_right ? SIDE_LEFT : SIDE_RIGHT;
    } else { /* the one that bears less */
        const bool on_right = vec2_len(vec2_sub(falls, right)) < vec2_len(vec2_sub(falls, left));
        side = on_right ? SIDE_LEFT : SIDE_RIGHT;
    }
    /* Whoever goes somewhere sets no foot twice: his weight may push it out of the guard each
     * time, and he would tread on the spot. */
    if (goes && !wish->cuts && f->foot[side].went_last) {
        return false;
    }
    const Vec2 other = level(f->foot[1 - side].to);
    *plan = (FootPlan){ side, vec2_add(other, guard_from(f, side)), step_s, false, false };
    return true;
}

static float points_astray(const Feet *f, int32_t side) {
    return fabsf(remainderf(toes_of(f, side) - f->foot[side].to_rad, TAU_F));
}
