#include "fight_tale.h"

#include <string.h>

#include "hash.h"
#include "hero_hat.h"
#include "hero_sword.h"

#define SHE BANDIT_KINDS
#define COME_FROM_M 7.6f
#define WAITS_AT_M 3.3f /* the thrower: to the side, and a little ahead */
#define WAITS_AHEAD_M 0.9f
#define DIFFERS_M 0.35f
#define COMES_MPS 1.1f
#define LOOKS_AHEAD_M 0.40f
#define TURNS_AWAY_M 1.0f
#define SLOWS_PER_S 1.7f
#define RUSH_MPS 3.5f
#define RUSH_FROM_M 5.6f
#define RUSH_BLOW_S 0.60f /* from the beginning of his blow to where it lands, running */
#define PRESSES_S 0.60f
#define THROWN_S 0.45f
#define BOTH_RUN_MPS 3.0f

#define COMES_MOST_S 16.0f /* nobody waits for ever for a man who cannot come */
#define WAITS_MOST_S 3.0f
#define RUNS_MOST_S 4.5f
#define ALONE_S 1.6f
#define RING_REACHES_M 3.5f
#define TURNS_S 0.4f
#define RISES_QUICK 1.6f
#define THROWER_RAD 1.31f /* the thrower's line, from the way the heavy one came */
#define THROWER_CUTS_M 0.95f
#define QUICK_CUTS_M 0.80f
#define RAISES_FROM_M 1.1f
#define BRAKES_PER_S 3.2f
#define BRAKES_BEFORE_M 0.10f
#define BOTH_MOST_S 2.6f
#define THROWN_ASIDE_RAD (-0.45f)
#define STICKS_FROM_M 0.75f
#define SLIDES_MPS 2.5f
#define SLIDES_S 0.2f
#define STILL_S 0.3f
#define ASLANT_RAD 0.65f
#define QUICK_WAITS_M 3.4f
#define STARES_S 0.5f
#define SECOND_FINDS_S 0.45f
#define GATHERS_M 1.75f
#define HER_BLADE_M 0.42f /* so far before her it lies */
#define CLEARS_M 0.12f
#define BREATH_S 4.2f
#define BEYOND_M 0.22f
#define DASH_S 0.20f
#define DASH_M 2.4f
#define SLOWS 0.92f /* when she is about to go */

typedef struct {
    Fight *fight;
    FightTale *tale;
    FighterWish *wish;
    const Terrain *terrain;
    float dt_s;
} Telling;

/* one hand, the point low beside her: all she does while nothing has to be done */
static const MovePose AT_REST = {
    { 0.12f, -0.26f, -0.50f }, { 0.45f, -0.12f, -0.88f }, { 0.88f, 0, 0.45f }, 0, 0, 0, 0
};
/* across before and over her: there his blade ends */
static const MovePose STOPS = { { 0.44f, -0.34f, 0.30f },
                                { 0.12f, 0.97f, 0.20f },
                                { 0.45f, -0.20f, 0.87f },
                                0.04f,
                                -0.10f,
                                0.02f,
                                0 };
/* a turn of the wrist, a hand's breadth ahead */
/* the wrist and the shoulder go through him, half an arm's length */
static const MovePose TURNS = { { 0.62f, -0.10f, 0.10f },
                                { 0.88f, 0.42f, 0.22f },
                                { 0.40f, -0.85f, 0.10f },
                                0.18f,
                                0.42f,
                                0.12f,
                                0.03f };
/* she turns about: the point ahead of her, or her own foot would step through the blade */
static const MovePose TURNED = {
    { 0.30f, -0.27f, -0.30f }, { 0.93f, 0.05f, -0.36f }, { 0.36f, 0, 0.93f }, 0, 0, 0, 0
};
/* on the way up: clear of her own knee */
static const MovePose BRINGS_UP = {
    { 0.40f, -0.32f, -0.05f }, { 0.95f, 0.10f, 0.30f }, { -0.30f, 0, 0.95f }, 0, 0, 0, 0
};
/* against three: flat before her brow, low enough for the smallest of them */
static const MovePose STOPS_ALL = {
    { 0.36f, -0.44f, 0.34f }, { 0.10f, 0.98f, 0.10f }, { 0, -0.10f, 0.99f }, 0, 0, 0, 0.02f
};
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

static FighterMake make_of(BanditKind kind) {
    static const float KG[BANDIT_KINDS] = { 70, 98, 60 },
                       SWORD_KG[BANDIT_KINDS] = { 1.1f, 2.1f, 0.8f },
                       STRONG[BANDIT_KINDS] = { 1.1f, 1.7f, 1 },
                       QUICK[BANDIT_KINDS] = { 1, 0.78f, 1.2f };
    return (FighterMake){ .build = bandit_build(kind),
                          .body_kg = KG[kind],
                          .blade_m = bandit_blade_m(kind),
                          .hilt_m = bandit_hilt_m(kind),
                          .sword_kg = SWORD_KG[kind],
                          .strength = STRONG[kind],
                          .quick = QUICK[kind],
                          .firm = 3 };
}

static void hold(FightTale *tale, const MovePose *pose, float in_s) {
    tale->held = move_between(&tale->held, &tale->holds,
                              clampf(tale->hold_s / fmaxf(tale->hold_long_s, 1e-4f), 0, 1));
    tale->holds = *pose;
    tale->hold_s = 0;
    tale->hold_long_s = in_s;
}

static MovePose held_now(const FightTale *tale) { /* sets out at once and comes to rest softly */
    const float t = clampf(tale->hold_s / fmaxf(tale->hold_long_s, 1e-4f), 0, 1), left = 1 - t;
    const float share = 1 - left * left * left;
    MovePose pose = move_between(&tale->held, &tale->holds, share);
    pose.guard.x += CLEARS_M * sinf(PI_F * share); /* past her own knee */
    return pose;
}

static void next(FightTale *tale, TaleBeat beat) {
    tale->beat = beat;
    tale->beat_s = 0;
}

/* small things vary with the seed, never the story */
static float differs(const Fight *fight, int32_t kind, int32_t what) {
    return DIFFERS_M * (2 * hash_unit(kind, what, fight->seed) - 1);
}

void fight_tale_begin(FightTale *tale, Fight *fight, const Terrain *terrain, Vec2 place, Vec2 way) {
    memset(tale, 0, sizeof *tale);
    tale->place = place;
    tale->way = vec2_norm(way);
    tale->dash_s = -1;
    const Vec2 left = { -tale->way.y, tale->way.x };
    const float from_rad = atan2f(way.y, way.x);
    const FighterMake her = { .build = HER_BUILD,
                              .body_kg = 54,
                              .blade_m = BLADE_M,
                              .hilt_m = 0.26f,
                              .sword_kg = SWORD_MASS_KG,
                              .strength = 1,
                              .quick = 1,
                              .firm = 1,
                              .hat_radius_m = HAT_RADIUS_M,
                              .hat_apex_m = HAT_APEX_M,
                              .legend = true };
    tale->of[SHE] = fight_add(fight, &her, terrain, place, from_rad);
    static const float ASIDE_M[BANDIT_KINDS] = { 2.0f, 0, -2.0f },
                       LATER_M[BANDIT_KINDS] = { 0.8f, 0, 0.5f };
    for (int32_t kind = 0; kind < BANDIT_KINDS; kind++) {
        const FighterMake make = make_of((BanditKind)kind);
        const Vec2 at =
            vec2_add(vec2_add(place, vec2_scale(tale->way, COME_FROM_M + LATER_M[kind] +
                                                               differs(fight, kind, 0))),
                     vec2_scale(left, ASIDE_M[kind] + differs(fight, kind, 1)));
        tale->of[kind] = fight_add(fight, &make, terrain, at, from_rad + PI_F);
    }
    tale->held = tale->holds = AT_REST;
    tale->hold_long_s = 1;
    tale->hold_s = 1;
}

/* ---- */

static Fighter *man(const Telling *t, BanditKind kind) {
    return &t->fight->all[t->tale->of[kind]];
}

static Vec2 level(Vec3 v) {
    return (Vec2){ v.x, v.y };
}

/* He walks to `to` and stands there, looking at her. */
static float goes_to(const Telling *t, BanditKind kind, Vec2 to, float mps) {
    FighterWish *wish = &t->wish[t->tale->of[kind]];
    const Vec2 off = vec2_sub(to, level(man(t, kind)->hips));
    const float far_m = vec2_len(off);
    /* whoever has far to go looks where he goes; once he faces her, a little way does not turn him
     */
    const bool faces = man(t, kind)->wish.at >= 0;
    if (far_m > (faces ? TURNS_AWAY_M : LOOKS_AHEAD_M)) {
        wish->at = -1;
        wish->face_rad = atan2f(off.y, off.x);
    }
    wish->go_mps = far_m < 0.12f ? (Vec2){ 0, 0 }
                                 : vec2_scale(off, clampf(SLOWS_PER_S * far_m, 0.7f, mps) / far_m);
    wish->hurry = mps > 1 ? 1 : 0.2f;
    return far_m;
}

static Vec2 beside_her(const FightTale *tale, float ahead_m, float left_m) {
    const Vec2 left = { -tale->way.y, tale->way.x };
    return vec2_add(tale->place,
                    vec2_add(vec2_scale(tale->way, ahead_m), vec2_scale(left, left_m)));
}

/* where the quick one comes in from: behind her and aslant, so that his blade and the thrower's
 * cross and do not lie along each other */
static Vec2 quick_from(const FightTale *tale, float far_m) {
    return beside_her(tale, -far_m * cosf(ASLANT_RAD), -far_m * sinf(ASLANT_RAD));
}

static bool fetches_sword(const Telling *t, BanditKind kind);

static void sign(FightTale *tale, TaleSignKind kind, Vec3 at, Vec3 to, float hard) {
    tale->sign = (TaleSign){ kind, at, to, hard };
}

static void they_come(const Telling *t) {
    FightTale *tale = t->tale;
    const float thrower_m =
        goes_to(t, BANDIT_THROWER, beside_her(tale, WAITS_AHEAD_M, WAITS_AT_M), COMES_MPS);
    const float quick_m = goes_to(t, BANDIT_QUICK, quick_from(tale, QUICK_WAITS_M), COMES_MPS);
    const float heavy_m = goes_to(t, BANDIT_HEAVY, beside_her(tale, RUSH_FROM_M, 0), COMES_MPS);
    t->wish[tale->of[BANDIT_HEAVY]].posture = POSTURE_HIGH;
    if ((thrower_m < 0.8f && quick_m < 0.8f && heavy_m < 0.4f && tale->beat_s > 1) ||
        tale->beat_s > COMES_MOST_S) {
        next(tale, BEAT_HE_RUSHES);
    }
}

static void he_rushes(const Telling *t) {
    FightTale *tale = t->tale;
    const Fighter *heavy = man(t, BANDIT_HEAVY), *she = &t->fight->all[tale->of[SHE]];
    FighterWish *wish = &t->wish[tale->of[BANDIT_HEAVY]];
    goes_to(t, BANDIT_HEAVY, tale->place, RUSH_MPS);
    wish->at = tale->of[SHE]; /* he sees nothing but her */
    wish->hurry = 1;
    wish->posture = POSTURE_HIGH;
    const float far_m = vec2_len(vec2_sub(level(heavy->hips), level(she->hips)));
    if (heavy->phase == PHASE_GUARD && far_m < fighter_reach_m(heavy) + RUSH_BLOW_S * RUSH_MPS) {
        wish->move = MOVE_CUT_DOWN;
    }
    if (heavy->phase == PHASE_WIND_UP) {
        tale->eyes = heavy->phase_s / heavy->phase_long_s;
        if (heavy->phase_long_s - heavy->phase_s < 0.05f && tale->holds.guard.z < 0) {
            hold(tale, &STOPS, 0.13f); /* not before it must be */
        }
    }
    if (heavy->pressed) {
        next(tale, BEAT_STOPPED);
        sign(tale, SIGN_CRACK, she->hips, she->hips, 1);
    }
}

/* The other two see it. */
static void they_watch(const Telling *t, float fear) {
    const BanditKind kinds[2] = { BANDIT_THROWER, BANDIT_QUICK };
    for (int32_t i = 0; i < 2; i++) {
        FighterWish *wish = &t->wish[t->tale->of[kinds[i]]];
        wish->fear = fear;
        wish->posture = POSTURE_MIDDLE;
    }
}

static void stopped(const Telling *t) {
    FightTale *tale = t->tale;
    tale->eyes = 1;
    they_watch(t, 0.5f);
    t->wish[tale->of[BANDIT_HEAVY]].go_mps = vec2_scale(tale->way, -0.8f); /* he shoves, in vain */
    t->wish[tale->of[BANDIT_HEAVY]].hurry = 1;
    if (tale->beat_s > PRESSES_S && tale->holds.guard.z > 0.2f) {
        hold(tale, &TURNS, 0.17f);
    }
    if (tale->beat_s > PRESSES_S + 0.06f) {
        const Vec2 way = vec2_rot(tale->way, THROWN_ASIDE_RAD); /* not into her way */
        const Vec3 her = t->fight->all[tale->of[SHE]].hips;
        fight_throw(t->fight, tale->of[BANDIT_HEAVY], (Vec3){ 5.0f * way.x, 5.0f * way.y, 3.7f },
                    (Vec3){ -1.3f * way.y, 1.3f * way.x, 0.5f });
        sign(tale, SIGN_RING, her, her, 0.8f);
        next(tale, BEAT_THROWN);
    }
}

static void thrown(const Telling *t) {
    FightTale *tale = t->tale;
    tale->eyes = fmaxf(1 - tale->beat_s, 0);
    they_watch(t, 1);
    if (tale->beat_s > THROWN_S) {
        hold(tale, &AT_REST, 0.7f);
        next(tale, BEAT_STILL);
    }
}

/* One breath: out of fear comes rage. Her head goes to the next one before he moves. */
static void still(const Telling *t) {
    FightTale *tale = t->tale;
    they_watch(t, 0);
    t->wish[tale->of[BANDIT_THROWER]].posture = t->wish[tale->of[BANDIT_QUICK]].posture =
        POSTURE_HIGH;
    FighterWish *hers = &t->wish[tale->of[SHE]];
    hers->looks = true;
    hers->looks_at = tale->of[BANDIT_QUICK];
    if (tale->beat_s > STILL_S) {
        next(tale, BEAT_BOTH_COME);
    }
}

/* a cut that means it goes through her */
static Vec2 beyond_her(const Telling *t, BanditKind kind) {
    const Vec2 way = vec2_norm(vec2_sub(t->tale->place, level(man(t, kind)->hips)));
    return vec2_add(t->tale->place, vec2_scale(way, BEYOND_M));
}

static float blow_s(const Fighter *f, FighterMove move) { /* from its beginning to where it lands */
    return (move_phase_s(move, PHASE_WIND_UP) + move_phase_s(move, PHASE_CUT)) / f->make.quick;
}

/* until his blow lands, if from now on he runs at mps to cut at `to` */
static float lands_in_s(const Telling *t, BanditKind kind, FighterMove move, float mps, Vec2 to) {
    const Fighter *f = man(t, kind);
    if (f->phase == PHASE_WIND_UP) {
        return (f->phase_long_s - f->phase_s + move_phase_s(move, PHASE_CUT)) / f->make.quick;
    }
    const float far_m = vec2_len(vec2_sub(to, level(f->hips)));
    return blow_s(f, move) + fmaxf(far_m - fighter_reach_m(f) - blow_s(f, move) * mps, 0) / mps;
}

/* He runs at her and begins the blow while he runs. */
static void runs_in(const Telling *t, BanditKind kind, FighterMove move, float mps, Vec2 to) {
    const Fighter *f = man(t, kind);
    FighterWish *wish = &t->wish[t->tale->of[kind]];
    wish->at = t->tale->of[SHE]; /* he sees nothing but her */
    wish->go_mps = vec2_scale(vec2_norm(vec2_sub(to, level(f->hips))), mps);
    wish->hurry = 1;
    if (f->phase == PHASE_GUARD && lands_in_s(t, kind, move, mps, to) <= blow_s(f, move) + 0.001f) {
        wish->move = move;
    }
}

/* where he stands when he cuts at her, on the line he comes in by */
static Vec2 cuts_from(const FightTale *tale, BanditKind kind) {
    return kind == BANDIT_THROWER ? beside_her(tale, THROWER_CUTS_M * cosf(THROWER_RAD),
                                               THROWER_CUTS_M * sinf(THROWER_RAD))
                                  : quick_from(tale, QUICK_CUTS_M);
}

/* Both run in from two sides and raise their swords on the way; who is there first waits for the
 * other. Then time nearly stands, and she goes. */
static void both_come(const Telling *t) {
    FightTale *tale = t->tale;
    const BanditKind kinds[2] = { BANDIT_THROWER, BANDIT_QUICK };
    const FighterMove moves[2] = { MOVE_CUT_DOWN, MOVE_CUT_ACROSS };
    bool ready = true;
    for (int32_t i = 0; i < 2; i++) {
        const Fighter *f = man(t, kinds[i]);
        FighterWish *wish = &t->wish[tale->of[kinds[i]]];
        const Vec2 off = vec2_sub(cuts_from(tale, kinds[i]), level(f->hips));
        const float far_m = vec2_len(off);
        wish->go_mps = far_m < 0.06f
                           ? (Vec2){ 0, 0 }
                           : vec2_scale(off, clampf(BRAKES_PER_S * (far_m - BRAKES_BEFORE_M), 0.5f,
                                                    BOTH_RUN_MPS) /
                                                 far_m);
        wish->hurry = 1;
        wish->aims = true;
        wish->aim = beyond_her(t, kinds[i]);
        wish->posture = POSTURE_HIGH;
        wish->holds = true;
        if (f->phase == PHASE_GUARD && far_m < RAISES_FROM_M) {
            wish->move = moves[i];
        }
        ready = ready && f->phase == PHASE_WIND_UP && f->phase_s >= 0.99f * f->phase_long_s &&
                far_m < 0.32f && vec2_len(level(f->hips_mps)) < 0.5f;
    }
    tale->eyes = clampf(3 * (tale->beat_s - 0.8f), 0, 1);
    if (ready || tale->beat_s > BOTH_MOST_S) {
        const Fighter *she = &t->fight->all[tale->of[SHE]];
        /* out between the two, away from him who lies there: so all three will be before her */
        const Vec2 lies = level(man(t, BANDIT_HEAVY)->body.joint[JOINT_PELVIS]),
                   out = vec2_norm(vec2_sub(level(she->hips), lies));
        tale->dash_from = level(she->hips);
        tale->dash_to = vec2_add(tale->dash_from, vec2_scale(out, DASH_M));
        tale->dash_by = vec2_lerp(tale->dash_from, tale->dash_to, 0.5f);
        tale->dash_from_rad = she->face_rad;
        tale->dash_to_rad = atan2f(out.y, out.x);
        tale->dash_s = 0;
        next(tale, BEAT_GONE);
    }
}

static void gone(const Telling *t) {
    FightTale *tale = t->tale;
    const BanditKind kinds[2] = { BANDIT_THROWER, BANDIT_QUICK };
    for (int32_t i = 0; i < 2; i++) { /* they still cut at where she was */
        FighterWish *wish = &t->wish[tale->of[kinds[i]]];
        wish->aims = true;
        wish->aim = beyond_her(t, kinds[i]);
        wish->posture = POSTURE_HIGH;
    }
    /* his level cut stops where she should have been, and the other blade comes down on it */
    const Fighter *other = man(t, BANDIT_THROWER);
    const Vec3 point = vec3_add(other->sword.pose.guard,
                                vec3_scale(other->sword.pose.axes.fwd, other->make.blade_m));
    const bool is_down =
        other->phase > PHASE_CUT && point.z < man(t, BANDIT_QUICK)->sword.pose.guard.z - 0.3f;
    t->wish[tale->of[BANDIT_QUICK]].holds =
        man(t, BANDIT_QUICK)->phase == PHASE_CUT && !is_down && !tale->met;
    const Fighter *quick = man(t, BANDIT_QUICK); /* the one from above waits for the level one */
    t->wish[tale->of[BANDIT_THROWER]].holds =
        other->phase == PHASE_WIND_UP &&
        (quick->phase < PHASE_CUT ||
         (quick->phase == PHASE_CUT && quick->phase_s < 0.3f * quick->phase_long_s));
    tale->met = tale->met ||
                t->fight->touches[MEETS_STEEL][tale->of[BANDIT_THROWER]][tale->of[BANDIT_QUICK]];
    tale->eyes = 1;
    /* she waits a breath in the time that stands, then she is gone; then it goes on */
    const float waits_s = 0.30f, share = (tale->beat_s - waits_s) / DASH_S;
    tale->slow = share < 1 ? SLOWS : 0;
    if (share > 0 && tale->dash_s >= 0) {
        if (tale->dash_s == 0) { /* her arm goes back only when nothing is there any more */
            hold(tale, &GOES, 2 * DASH_S);
        }
        tale->dash_s += t->dt_s;
        const float s = clampf(share, 0, 1), k = 1 - s;
        const Vec2 at = vec2_add(
            vec2_add(vec2_scale(tale->dash_from, k * k), vec2_scale(tale->dash_by, 2 * s * k)),
            vec2_scale(tale->dash_to, s * s));
        FighterWish *hers = &t->wish[tale->of[SHE]];
        hers->dashes = true;
        hers->dash_to = at;
        hers->face_rad =
            tale->dash_from_rad + s * remainderf(tale->dash_to_rad - tale->dash_from_rad, TAU_F);
        const Vec3 was = t->fight->all[tale->of[SHE]].hips;
        if (tale->dash_s <= t->dt_s) { /* the air shuts where she was */
            sign(tale, SIGN_RING, was, was, 0.45f);
        } else {
            sign(tale, SIGN_STREAK, was, (Vec3){ at.x, at.y, was.z }, 1);
        }
        if (s >= 1) {
            tale->dash_s = -1;
            hold(tale, &IS_THERE, 0.12f);
        }
    }
    if (tale->met || share > 3) {
        tale->stare_s += t->dt_s;
    }
    if (tale->stare_s > 0.25f) { /* nobody lies there; each has the other's eyes before him */
        for (int32_t i = 0; i < 2; i++) {
            FighterWish *wish = &t->wish[tale->of[kinds[i]]];
            wish->aims = false;
            wish->at = tale->of[kinds[1 - i]];
            wish->looks = true;
            wish->looks_at = wish->at;
            wish->posture = POSTURE_MIDDLE;
            wish->fear = 0.35f;
        }
    }
    if (tale->stare_s > 0.25f + STARES_S) {
        next(tale, BEAT_BEHIND_THEM);
    }
}

/* He goes to where his sword stands and pulls it out; true while he is at it. */
static bool fetches_sword(const Telling *t, BanditKind kind) {
    const Fighter *f = man(t, kind);
    if (f->sword.where == SWORD_IN_HANDS) {
        return f->phase != PHASE_GUARD;
    }
    const Vec2 hilt = level(f->sword.pose.guard), off = vec2_sub(hilt, level(f->hips));
    const float far_m = goes_to(t, kind, vec2_sub(hilt, vec2_scale(vec2_norm(off), 0.40f)), 2.6f);
    FighterWish *wish = &t->wish[t->tale->of[kind]];
    wish->at = -1;
    wish->face_rad = atan2f(off.y, off.x);
    if (far_m < 0.12f) {
        wish->go_mps = (Vec2){ 0, 0 };
    }
    if (far_m < 0.35f) { /* fight_take knows whether he reaches it */
        fight_take(t->fight, t->tale->of[kind]);
    }
    return true;
}

/* One finds her, then the other. */
static void behind_them(const Telling *t) {
    FightTale *tale = t->tale;
    tale->eyes = fmaxf(1 - tale->beat_s, 0);
    FighterWish *thrower = &t->wish[tale->of[BANDIT_THROWER]],
                *quick = &t->wish[tale->of[BANDIT_QUICK]];
    thrower->posture = quick->posture = POSTURE_MIDDLE;
    thrower->fear = 0.8f;
    if (tale->beat_s <
        SECOND_FINDS_S) { /* he still looks at the other's face, and sees it change */
        quick->at = tale->of[BANDIT_THROWER];
        quick->looks = true;
        quick->looks_at = quick->at;
    }
    quick->fear = tale->beat_s < SECOND_FINDS_S ? 0.35f : 1;
    if (man(t, BANDIT_HEAVY)->phase != PHASE_FALLS && !fetches_sword(t, BANDIT_HEAVY)) {
        goes_to(t, BANDIT_HEAVY, level(t->fight->all[tale->of[SHE]].hips), 1.4f);
        t->wish[tale->of[BANDIT_HEAVY]].posture = POSTURE_HIGH;
    }
    if (tale->beat_s > SECOND_FINDS_S + 0.25f) {
        /* from now on her place is here, and she turns to him who comes again */
        const Fighter *she = &t->fight->all[tale->of[SHE]];
        tale->place = level(she->hips);
        const Vec2 heavy = vec2_sub(level(man(t, BANDIT_HEAVY)->hips), tale->place);
        tale->way = vec2_norm(heavy);
        hold(tale, &TURNED, 0.6f);
        next(tale, BEAT_GATHER);
    }
}

/* from front left, front and front right: every blade crosses hers and has its own place on it */
static Vec2 around_her(const FightTale *tale, int32_t kind, float far_m) {
    static const float SIDE_RAD[BANDIT_KINDS] = { 0.75f, 0, -0.52f };
    return beside_her(tale, far_m * cosf(SIDE_RAD[kind]), far_m * sinf(SIDE_RAD[kind]));
}

/* The two get their distance back; the heavy one is on his way with his sword. */
static void gather(const Telling *t) {
    FightTale *tale = t->tale;
    const BanditKind kinds[2] = { BANDIT_THROWER, BANDIT_QUICK };
    for (int32_t i = 0; i < 2; i++) {
        FighterWish *wish = &t->wish[tale->of[kinds[i]]];
        goes_to(t, kinds[i], around_her(tale, kinds[i], GATHERS_M),
                kinds[i] == BANDIT_QUICK ? 2.2f : 1.1f);
        wish->at = tale->of[SHE];
        wish->hurry = 1;
        wish->posture = POSTURE_HIGH;
    }
    FighterWish *hers = &t->wish[tale->of[SHE]];
    hers->face_rad = atan2f(tale->way.y, tale->way.x);
    hers->looks = true;
    hers->looks_at = tale->of[BANDIT_HEAVY];
    const bool comes = man(t, BANDIT_HEAVY)->phase == PHASE_GUARD &&
                       man(t, BANDIT_HEAVY)->sword.where == SWORD_IN_HANDS;
    if (tale->beat_s > TURNS_S && (comes || tale->beat_s > WAITS_MOST_S)) {
        tale->alone = !comes; /* nobody waits for ever: the two do it without him */
        tale->place = level(t->fight->all[tale->of[SHE]].hips); /* she has turned about */
        next(tale, BEAT_ALL_COME);
    }
}

/* The heavy one runs in; the other two strike just before him: one, two, and all his weight. */
static void all_come(const Telling *t) {
    /* each his own place on her blade */
    static const float ALONG_M[BANDIT_KINDS] = { 0.16f, 0, -0.14f };
    static const float CUTS_M[BANDIT_KINDS] = { 1.20f, 0, 0.88f };
    static const float BEFORE_S[BANDIT_KINDS] = { 0.17f, 0, 0.34f };
    FightTale *tale = t->tale;
    if (!tale->guards) { /* she still sets her feet, and they come to where she is */
        tale->place = level(t->fight->all[tale->of[SHE]].hips);
    }
    const Vec2 heavy_at = tale->place;
    const float lands_s = tale->alone
                              ? ALONE_S - tale->beat_s
                              : lands_in_s(t, BANDIT_HEAVY, MOVE_CUT_DOWN, RUSH_MPS, heavy_at);
    int32_t pressed = 0;
    for (int32_t kind = 0; kind < BANDIT_KINDS; kind++) {
        const Fighter *f = man(t, (BanditKind)kind);
        FighterWish *wish = &t->wish[tale->of[kind]];
        pressed += f->pressed;
        wish->aims = true;
        if (kind == BANDIT_HEAVY) {
            if (!tale->falls_now && !tale->alone) {
                runs_in(t, BANDIT_HEAVY, MOVE_CUT_DOWN, RUSH_MPS, heavy_at);
            }
        } else {
            const float left_s = tale->falls_now ? 0 : lands_s - BEFORE_S[kind];
            goes_to(t, (BanditKind)kind, around_her(tale, kind, CUTS_M[kind]), 1.6f);
            wish->hurry = 1;
            wish->holds = left_s > move_phase_s(MOVE_CUT_DOWN, PHASE_CUT) / f->make.quick;
            if (f->phase != PHASE_GUARD) {
                wish->go_mps = (Vec2){ 0, 0 };
            } else if (!tale->struck[kind] && left_s < blow_s(f, MOVE_CUT_DOWN)) {
                wish->move = MOVE_CUT_DOWN;
                tale->struck[kind] = true;
            }
        }
        wish->at = tale->of[SHE];
        wish->aim = beside_her(tale, HER_BLADE_M, ALONG_M[kind]);
        wish->posture = POSTURE_HIGH;
    }
    t->wish[tale->of[SHE]].face_rad = atan2f(tale->way.y, tale->way.x);
    tale->eyes = clampf(1.4f - lands_s, 0, 1);
    if (lands_s < 0.68f && !tale->guards) { /* late, and at once */
        tale->guards = true;
        hold(tale, &BRINGS_UP, 0.10f);
    } else if (tale->guards && tale->holds.guard.z < 0 && tale->hold_s >= tale->hold_long_s) {
        hold(tale, &STOPS_ALL, 0.10f);
    }
    const Fighter *heavy = man(t, BANDIT_HEAVY);
    if (!tale->falls_now &&
        (tale->alone ? lands_s < 0 : heavy->phase > PHASE_CUT || tale->beat_s > RUNS_MOST_S)) {
        tale->falls_now = true;
        tale->beat_s = 0;
    }
    if (heavy->pressed || (tale->falls_now && tale->beat_s > 0.3f)) {
        tale->pressed = pressed;
        const Vec3 her = t->fight->all[tale->of[SHE]].hips;
        sign(tale, SIGN_CRACK, her, her, 1);
        next(tale, BEAT_ALL_ON_HER);
    }
}

/* The ground breaks under her; she does not. Then it goes back to where it came from. */
static void all_on_her(const Telling *t) {
    FightTale *tale = t->tale;
    tale->eyes = 1;
    t->wish[tale->of[SHE]].face_rad = atan2f(tale->way.y, tale->way.x);
    for (int32_t kind = 0; kind < BANDIT_KINDS; kind++) {
        FighterWish *wish = &t->wish[tale->of[kind]];
        wish->aims = true;
        wish->aim = level(man(t, (BanditKind)kind)->sword.pose.guard); /* he leans on it */
        wish->aim = vec2_lerp(wish->aim, tale->place, 0.6f);
        wish->hurry = 1;
    }
    if (tale->beat_s < ALL_PRESS_S) {
        return;
    }
    const Vec3 her = t->fight->all[tale->of[SHE]].hips;
    for (int32_t kind = 0; kind < BANDIT_KINDS; kind++) {
        static const float MPS[BANDIT_KINDS] = { 7.4f, 6.6f, 8.2f };
        const Vec2 off = vec2_sub(level(man(t, (BanditKind)kind)->hips), level(her)),
                   out = vec2_norm(off);
        if (vec2_len(off) > RING_REACHES_M || man(t, (BanditKind)kind)->phase == PHASE_FALLS) {
            continue;
        }
        fight_throw(t->fight, tale->of[kind], (Vec3){ MPS[kind] * out.x, MPS[kind] * out.y, 3.8f },
                    (Vec3){ -1.4f * out.y, 1.4f * out.x, 0.6f * (float)(kind - 1) });
    }
    sign(tale, SIGN_RING, her, her, 1);
    next(tale, BEAT_THEY_LIE);
}

static void they_lie(const Telling *t) {
    FightTale *tale = t->tale;
    tale->eyes = fmaxf(1 - 0.5f * tale->beat_s, 0);
    t->wish[tale->of[SHE]].face_rad = atan2f(tale->way.y, tale->way.x);
    if (tale->beat_s > 0.8f && tale->holds.guard.z > 0) {
        hold(tale, &AT_REST, 1.4f);
    }
}

/* The first man down: the ground knocks the sword out of his hand, it whirls up and stands beside
 * him; he gets up at once and takes it. */
static void comes_back(const Telling *t) {
    const int32_t which = t->tale->of[BANDIT_HEAVY];
    const Fighter *f = &t->fight->all[which];
    if (f->phase == PHASE_FALLS) { /* f->hips stand still while he falls */
        const Vec3 at = f->body.joint[JOINT_PELVIS];
        const Vec2 mps = vec2_scale(level(vec3_sub(at, f->body.prev[JOINT_PELVIS])), 1 / t->dt_s);
        if (at.z - terrain_height(t->terrain, at.x, at.y) > 0.35f || f->rises) {
            return;
        }
        if (f->sword.where == SWORD_IN_HANDS && vec2_len(mps) < SLIDES_MPS) {
            const Vec2 lies = vec2_add(level(at), vec2_scale(mps, SLIDES_S));
            const Vec2 to_her = vec2_norm(vec2_sub(t->tale->place, lies));
            const Vec2 sticks = vec2_add(lies, vec2_scale(vec2_rot(to_her, 0.6f), STICKS_FROM_M));
            const float z = terrain_height(t->terrain, sticks.x, sticks.y);
            fight_disarm(t->fight, which, (Vec3){ sticks.x, sticks.y, z }, 0.7f);
        }
        if (vec2_len(mps) < 0.3f && f->sword.where != SWORD_IN_HANDS) {
            fight_rise(t->fight, which, t->terrain, RISES_QUICK);
        }
    } else if (t->tale->beat >= BEAT_STILL && t->tale->beat <= BEAT_GATHER) {
        fetches_sword(t, BANDIT_HEAVY);
    }
}

void fight_tale_step(FightTale *tale, Fight *fight, const Terrain *terrain, FighterWish wish[],
                     float dt_s) {
    static void (*const TELL[BEAT_COUNT])(const Telling *) = {
        they_come, he_rushes,   stopped, thrown,   still,      both_come,
        gone,      behind_them, gather,  all_come, all_on_her, they_lie,
    };
    const Telling t = { fight, tale, wish, terrain, dt_s };
    tale->sign = (TaleSign){ .kind = SIGN_NONE };
    tale->beat_s += dt_s;
    tale->hold_s += dt_s;
    for (int32_t i = 0; i < fight->count; i++) {
        wish[i] = (FighterWish){ .at = tale->of[SHE] };
    }
    const Fighter *she = &fight->all[tale->of[SHE]];
    wish[tale->of[SHE]] = (FighterWish){ .at = -1, .face_rad = she->face_rad };
    if (tale->beat > BEAT_STOPPED && tale->beat <= BEAT_GATHER) {
        comes_back(&t);
    }
    TELL[tale->beat](&t);
    for (int32_t kind = 0; kind < BANDIT_KINDS; kind++) {
        wish[tale->of[kind]].slow = tale->slow;
    }
    FighterWish *hers = &wish[tale->of[SHE]];
    hers->poses = hers->one_hand = true;
    hers->pose = held_now(tale);
    /* she breathes: four seconds, and her weight goes with it */
    const float breath = sinf(TAU_F * (float)fight->step * dt_s / BREATH_S);
    hers->pose.guard.z += 0.006f * breath;
    hers->pose.ahead += 0.007f * breath;
    hers->pose.down_m += 0.004f * (1 - breath);
}
