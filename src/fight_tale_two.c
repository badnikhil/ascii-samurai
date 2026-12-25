/* The second part: the other two come at her from both sides. Time nearly stands, she goes out
 * between them, and their blades meet where she was. They stare at each other; then they find her.
 */
#include "fight_telling.h"

#define STILL_S 0.3f
/* the two run in */
#define BOTH_RUN_MPS 3.0f
#define SLOWEST_MPS 0.5f
#define BRAKES_PER_S 3.2f
#define BRAKES_BEFORE_M 0.10f
#define STANDS_THERE_M 0.06f
#define RAISES_FROM_M 1.1f
#define THROWER_RAD 1.31f /* his line, from the way the heavy one came */
#define THROWER_CUTS_M 0.95f
#define QUICK_CUTS_M 0.80f
#define BEYOND_M 0.22f /* a cut that means it goes through her */
#define NEAR_ENOUGH_M 0.32f
#define STANDS_MPS 0.5f
#define WOUND_SHARE 0.99f
#define BOTH_MOST_S 2.6f
#define EYES_FROM_S 0.8f
#define EYES_PER_S 3
/* she goes */
#define SLOWS 0.92f   /* their time */
#define WAITS_S 0.30f /* a breath, in the time that stands */
#define DASH_S 0.20f
#define DASH_M 2.4f
#define AIR_SHUTS_HARD 0.45f /* where she was */
#define ARRIVES_IN_S 0.12f
/* their blades */
#define PASSED_M 0.3f        /* the point from above is so far under the level blade */
#define LEVEL_ONE_SHARE 0.3f /* so much of his cut is done when the other one cuts */
#define MISSED_SHARES 3      /* of her dash: then it goes on without a clash */
#define SHOCK_S 0.25f
#define STARES_S 0.5f
#define STARES_FEAR 0.35f
#define FINDS_FEAR 0.8f
#define SECOND_FINDS_S 0.45f
#define BOTH_KNOW_S 0.25f /* after that */
#define RETURNS_MPS 1.4f
#define TURNS_IN_S 0.6f

static const BanditKind TWO[2] = { BANDIT_THROWER, BANDIT_QUICK };

static const MovePose GOES = { { 0.10f, -0.30f, -0.40f },
                               { -0.85f, -0.30f, -0.42f },
                               { 0, 0, -1 },
                               -0.10f,
                               -0.30f,
                               0.20f,
                               0.10f };
static const MovePose IS_THERE = { { 0.30f, -0.34f, -0.36f },
                                   { 0.60f, -0.72f, -0.35f },
                                   { 0, -0.40f, -0.90f },
                                   0.10f,
                                   0.20f,
                                   0,
                                   0.03f };
/* she turns about: the point ahead of her, or her own foot would step through the blade */
static const MovePose TURNED = {
    { 0.30f, -0.27f, -0.30f }, { 0.93f, 0.05f, -0.36f }, { 0.36f, 0, 0.93f }, 0, 0, 0, 0
};

static bool runs_to_his_place(const Telling *t, BanditKind kind, FighterMove move);
static void strike_at_her_place(const Telling *t, BanditKind kind);
static Vec2 cuts_from(const FightTale *tale, BanditKind kind);
static void begin_dash(const Telling *t);
static void blades_meet(const Telling *t);
static void dash(const Telling *t, float share);
static void stare(const Telling *t);

/* One breath: out of fear comes rage. Her head goes to the next one before he moves. */
void tale_still(const Telling *t) {
    for (int32_t i = 0; i < 2; i++) {
        FighterWish *wish = tale_wish(t, TWO[i]);
        wish->fear = 0;
        wish->posture = POSTURE_HIGH;
    }
    FighterWish *hers = tale_wish(t, TALE_SHE);
    hers->looks = true;
    hers->looks_at = t->tale->of[BANDIT_QUICK];
    if (t->tale->beat_s > STILL_S) {
        tale_next(t->tale, BEAT_BOTH_COME);
    }
}

/* They raise their swords on the way; who is there first waits for the other. */
void tale_both_come(const Telling *t) {
    FightTale *tale = t->tale;
    const bool thrower_waits = runs_to_his_place(t, BANDIT_THROWER, MOVE_CUT_DOWN),
               quick_waits = runs_to_his_place(t, BANDIT_QUICK, MOVE_CUT_ACROSS);
    tale->eyes = clampf(EYES_PER_S * (tale->beat_s - EYES_FROM_S), 0, 1);
    if ((thrower_waits && quick_waits) || tale->beat_s > BOTH_MOST_S) {
        begin_dash(t);
        tale_next(tale, BEAT_GONE);
    }
}

/* true when he stands there with his sword raised */
static bool runs_to_his_place(const Telling *t, BanditKind kind, FighterMove move) {
    const Fighter *f = tale_man(t, kind);
    FighterWish *wish = tale_wish(t, kind);
    const Vec2 off = vec2_sub(cuts_from(t->tale, kind), tale_level(f->hips));
    const float far_m = vec2_len(off);
    const float mps = clampf(BRAKES_PER_S * (far_m - BRAKES_BEFORE_M), SLOWEST_MPS, BOTH_RUN_MPS);
    wish->go_mps = far_m < STANDS_THERE_M ? (Vec2){ 0, 0 } : vec2_scale(off, mps / far_m);
    wish->hurry = 1;
    wish->holds = true;
    strike_at_her_place(t, kind);
    if (f->phase == PHASE_GUARD && far_m < RAISES_FROM_M) {
        wish->move = move;
    }
    const bool is_wound = f->phase == PHASE_WIND_UP && f->phase_s >= WOUND_SHARE * f->phase_long_s;
    return is_wound && far_m < NEAR_ENOUGH_M && vec2_len(tale_level(f->hips_mps)) < STANDS_MPS;
}

static Vec2 cuts_from(const FightTale *tale, BanditKind kind) {
    return kind == BANDIT_THROWER ? tale_beside_her(tale, THROWER_CUTS_M * cosf(THROWER_RAD),
                                                    THROWER_CUTS_M * sinf(THROWER_RAD))
                                  : tale_quick_from(tale, QUICK_CUTS_M);
}

static void strike_at_her_place(const Telling *t, BanditKind kind) {
    FighterWish *wish = tale_wish(t, kind);
    const Vec2 place = t->tale->place;
    const Vec2 way = vec2_norm(vec2_sub(place, tale_level(tale_man(t, kind)->hips)));
    wish->aims = true;
    wish->aim = vec2_add(place, vec2_scale(way, BEYOND_M));
    wish->posture = POSTURE_HIGH;
}

/* out between the two, away from him who lies there: so all three will be before her */
static void begin_dash(const Telling *t) {
    FightTale *tale = t->tale;
    const Fighter *she = tale_her(t);
    const Vec2 lies = tale_level(tale_man(t, BANDIT_HEAVY)->body.joint[JOINT_PELVIS]),
               out = vec2_norm(vec2_sub(tale_level(she->hips), lies));
    tale->dash_from = tale_level(she->hips);
    tale->dash_to = vec2_add(tale->dash_from, vec2_scale(out, DASH_M));
    tale->dash_by = vec2_lerp(tale->dash_from, tale->dash_to, 0.5f);
    tale->dash_from_rad = she->face_rad;
    tale->dash_to_rad = atan2f(out.y, out.x);
    tale->dash_s = 0;
}

void tale_gone(const Telling *t) {
    FightTale *tale = t->tale;
    strike_at_her_place(t, BANDIT_THROWER);
    strike_at_her_place(t, BANDIT_QUICK);
    blades_meet(t);
    tale->eyes = 1;
    const float share = (tale->beat_s - WAITS_S) / DASH_S;
    tale->slow = share < 1 ? SLOWS : 0;
    if (share > 0 && tale->dash_s >= 0) {
        dash(t, share);
    }
    if (tale->met || share > MISSED_SHARES) {
        tale->stare_s += t->dt_s;
    }
    if (tale->stare_s > SHOCK_S) {
        stare(t);
    }
    if (tale->stare_s > SHOCK_S + STARES_S) {
        tale_next(tale, BEAT_BEHIND_THEM);
    }
}

/* The level cut stops where she should have been, the one from above waits for it and comes down
 * on it. */
static void blades_meet(const Telling *t) {
    FightTale *tale = t->tale;
    const Fighter *above = tale_man(t, BANDIT_THROWER), *across = tale_man(t, BANDIT_QUICK);
    const Vec3 point = vec3_add(above->sword.pose.guard,
                                vec3_scale(above->sword.pose.axes.fwd, above->make.blade_m));
    const bool has_passed =
        above->phase > PHASE_CUT && point.z < across->sword.pose.guard.z - PASSED_M;
    const bool is_early =
        across->phase < PHASE_CUT ||
        (across->phase == PHASE_CUT && across->phase_s < LEVEL_ONE_SHARE * across->phase_long_s);
    tale_wish(t, BANDIT_QUICK)->holds = across->phase == PHASE_CUT && !has_passed && !tale->met;
    tale_wish(t, BANDIT_THROWER)->holds = above->phase == PHASE_WIND_UP && is_early;
    tale->met = tale->met ||
                t->fight->touches[MEETS_STEEL][tale->of[BANDIT_THROWER]][tale->of[BANDIT_QUICK]];
}

static void dash(const Telling *t, float share) {
    FightTale *tale = t->tale;
    if (tale->dash_s == 0) { /* her arm goes back only when nothing is there any more */
        tale_hold(tale, &GOES, 2 * DASH_S);
    }
    tale->dash_s += t->dt_s;
    const float s = clampf(share, 0, 1), k = 1 - s;
    const Vec2 at =
        vec2_add(vec2_add(vec2_scale(tale->dash_from, k * k), vec2_scale(tale->dash_by, 2 * s * k)),
                 vec2_scale(tale->dash_to, s * s));
    FighterWish *hers = tale_wish(t, TALE_SHE);
    hers->dashes = true;
    hers->dash_to = at;
    hers->face_rad =
        tale->dash_from_rad + s * remainderf(tale->dash_to_rad - tale->dash_from_rad, TAU_F);
    const Vec3 was = tale_her(t)->hips;
    if (tale->dash_s <= t->dt_s) {
        tale_sign(tale, SIGN_RING, was, was, AIR_SHUTS_HARD);
    } else {
        tale_sign(tale, SIGN_STREAK, was, (Vec3){ at.x, at.y, was.z }, 1);
    }
    if (s >= 1) {
        tale->dash_s = -1;
        tale_hold(tale, &IS_THERE, ARRIVES_IN_S);
    }
}

/* nobody lies there; each has the other's eyes before him */
static void stare(const Telling *t) {
    for (int32_t i = 0; i < 2; i++) {
        FighterWish *wish = tale_wish(t, TWO[i]);
        wish->aims = false;
        wish->at = t->tale->of[TWO[1 - i]];
        wish->looks = true;
        wish->looks_at = wish->at;
        wish->posture = POSTURE_MIDDLE;
        wish->fear = STARES_FEAR;
    }
}

/* One finds her, then the other: he still looks at the first one's face, and sees it change. */
void tale_behind_them(const Telling *t) {
    FightTale *tale = t->tale;
    FighterWish *thrower = tale_wish(t, BANDIT_THROWER), *quick = tale_wish(t, BANDIT_QUICK);
    const bool knows = tale->beat_s >= SECOND_FINDS_S;
    tale->eyes = fmaxf(1 - tale->beat_s, 0);
    thrower->posture = quick->posture = POSTURE_MIDDLE;
    thrower->fear = FINDS_FEAR;
    quick->fear = knows ? 1 : STARES_FEAR;
    if (!knows) {
        quick->at = tale->of[BANDIT_THROWER];
        quick->looks = true;
        quick->looks_at = quick->at;
    }
    if (tale_man(t, BANDIT_HEAVY)->phase != PHASE_FALLS && !tale_fetches_sword(t, BANDIT_HEAVY)) {
        (void)tale_goes_to(t, BANDIT_HEAVY, tale_level(tale_her(t)->hips), RETURNS_MPS);
        tale_wish(t, BANDIT_HEAVY)->posture = POSTURE_HIGH;
    }
    if (tale->beat_s > SECOND_FINDS_S + BOTH_KNOW_S) {
        /* from now on her place is here, and she turns to him who comes again */
        tale->place = tale_level(tale_her(t)->hips);
        tale->way = vec2_norm(vec2_sub(tale_level(tale_man(t, BANDIT_HEAVY)->hips), tale->place));
        tale_hold(tale, &TURNED, TURNS_IN_S);
        tale_next(tale, BEAT_GATHER);
    }
}
