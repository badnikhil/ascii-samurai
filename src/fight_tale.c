#include "fight_tale.h"

#include <string.h>

#include "hash.h"
#include "hero_hat.h"
#include "hero_sword.h"

#define SHE BANDIT_KINDS
#define COME_FROM_M 7.6f
#define WAITS_AT_M 2.7f /* to the side; and ahead: the other two give the heavy one room */
#define WAITS_AHEAD_M 2.4f
#define DIFFERS_M 0.35f
#define COMES_MPS 1.1f
#define LOOKS_AHEAD_M 0.40f
#define TURNS_AWAY_M 1.0f
#define SLOWS_PER_S 1.7f
#define STANDS_MPS 0.6f
#define RUSH_MPS 3.5f
#define RUSH_FROM_M 5.6f
#define RUSH_BLOW_S 0.60f /* from the beginning of his blow to where it lands, running */
#define PRESSES_S 0.60f
#define THROWN_ASIDE_RAD (-0.45f)
#define STICKS_ASIDE_RAD (-0.50f)
#define STICKS_FROM_M 8.2f
#define STILL_S 0.5f
#define STILL_MOST_S 6.0f
#define THROWER_FROM_M 2.0f /* there they stop, one breath long, and then come in together */
#define QUICK_FROM_M 1.9f
#define ASLANT_RAD 0.65f
#define QUICK_WAITS_M 3.4f
#define WALKS_MOST_S 4.0f
#define STARES_S 0.7f
#define SECOND_FINDS_S 0.55f
#define GATHERS_M 1.8f
#define COMES_BACK_MPS 2.2f
#define GATHERS_MOST_S 10.0f
#define HALF_RING_RAD 0.80f
#define HER_BLADE_M 0.42f /* so far before her it lies */
#define READY_S 0.45f
#define ALL_PRESS_S 0.8f
#define BREATH_S 4.2f
#define INTO_MPS 1.2f
#define THROWER_CUTS_M 0.95f /* from her: there he raises his sword */
#define QUICK_CUTS_M 0.80f
#define BEYOND_M 0.22f
#define DASH_S 0.16f
#define DASH_ASIDE_M 1.20f
#define DASH_BEYOND_M 1.35f
#define SLOWS 0.86f /* when she is about to go */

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
/* against three: flat before her brow, low enough for the smallest of them */
static const MovePose STOPS_ALL = {
    { 0.36f, -0.36f, 0.34f }, { 0.10f, 0.98f, 0.10f }, { 0, -0.10f, 0.99f }, 0, 0, 0, 0.02f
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
    return move_between(&tale->held, &tale->holds, 1 - left * left * left);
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

static bool stands(const Fighter *f) { /* or nearly */
    return f->phase == PHASE_GUARD && vec2_len(level(f->hips_mps)) < STANDS_MPS;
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
    if (thrower_m < 0.8f && quick_m < 0.8f && heavy_m < 0.4f && tale->beat_s > 1) {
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
        fight_throw(t->fight, tale->of[BANDIT_HEAVY], (Vec3){ 7.6f * way.x, 7.6f * way.y, 3.7f },
                    (Vec3){ -1.3f * way.y, 1.3f * way.x, 0.5f });
        /* the sword leaves him, and stands in the ground a little beside where he will lie */
        const Vec2 sticks =
            vec2_add(tale->place, vec2_scale(vec2_rot(tale->way, STICKS_ASIDE_RAD), STICKS_FROM_M));
        fight_disarm(t->fight, tale->of[BANDIT_HEAVY],
                     (Vec3){ sticks.x, sticks.y, terrain_height(t->terrain, sticks.x, sticks.y) },
                     0.9f);
        sign(tale, SIGN_RING, her, her, 0.8f);
        next(tale, BEAT_THROWN);
    }
}

static void thrown(const Telling *t) {
    FightTale *tale = t->tale;
    tale->eyes = fmaxf(1 - tale->beat_s, 0);
    they_watch(t, 1);
    if (tale->beat_s > 0.5f) {
        hold(tale, &AT_REST, 0.9f);
        next(tale, BEAT_STILL);
    }
}

/* The two look at each other, then at her, and go round to her sides. */
static void still(const Telling *t) {
    FightTale *tale = t->tale;
    t->wish[tale->of[BANDIT_QUICK]].posture = POSTURE_HIGH;
    const float a = tale->beat_s < 0.25f
                        ? 9
                        : goes_to(t, BANDIT_THROWER, beside_her(tale, THROWER_FROM_M, 0.05f), 1.1f),
                b = tale->beat_s < 0.25f
                        ? 9
                        : goes_to(t, BANDIT_QUICK, quick_from(tale, QUICK_FROM_M), 1.1f);
    t->wish[tale->of[BANDIT_THROWER]].posture = POSTURE_HIGH;
    FighterWish *hers = &t->wish[tale->of[SHE]];
    hers->looks = true;
    hers->looks_at = tale->of[tale->beat_s < 1.2f ? BANDIT_QUICK : BANDIT_THROWER];
    if (tale->beat_s > STILL_S && ((a < 0.35f && b < 0.35f) || tale->beat_s > STILL_MOST_S)) {
        next(tale, BEAT_BOTH_COME);
    }
}

/* a cut that means it goes through her */
static Vec2 beyond_her(const Telling *t, BanditKind kind) {
    const Vec2 way = vec2_norm(vec2_sub(t->tale->place, level(man(t, kind)->hips)));
    return vec2_add(t->tale->place, vec2_scale(way, BEYOND_M));
}

static bool is_wound(const Fighter *f) {
    return f->phase == PHASE_WIND_UP && f->phase_s >= 0.99f * f->phase_long_s;
}

/* Both come in from two sides and raise their swords; who is ready first waits for the other. Then
 * time nearly stands, and she goes. */
static void both_come(const Telling *t) {
    FightTale *tale = t->tale;
    const BanditKind kinds[2] = { BANDIT_THROWER, BANDIT_QUICK };
    const FighterMove moves[2] = { MOVE_CUT_DOWN, MOVE_CUT_ACROSS };
    const Vec2 from[2] = { beside_her(tale, THROWER_CUTS_M, 0), quick_from(tale, QUICK_CUTS_M) };
    for (int32_t i = 0; i < 2; i++) {
        const Fighter *f = man(t, kinds[i]);
        FighterWish *wish = &t->wish[tale->of[kinds[i]]];
        const float lacks_m = goes_to(t, kinds[i], from[i], INTO_MPS);
        wish->aims = true;
        wish->aim = beyond_her(t, kinds[i]);
        wish->at = tale->of[SHE];
        wish->posture = POSTURE_HIGH;
        wish->hurry = 1;
        wish->holds = true;
        if (f->phase != PHASE_GUARD) { /* his sword is up: he stands */
            wish->go_mps = (Vec2){ 0, 0 };
        }
        if (f->phase == PHASE_GUARD && (lacks_m < 0.17f || tale->beat_s > WALKS_MOST_S) &&
            tale->beat_s > 0.3f) {
            wish->move = moves[i];
        }
    }
    const Fighter *a = man(t, kinds[0]), *b = man(t, kinds[1]);
    tale->eyes = (is_wound(a) || is_wound(b)) ? 1 : 0;
    if (is_wound(a) && is_wound(b)) {
        const Fighter *she = &t->fight->all[tale->of[SHE]];
        const Vec2 him = level(a->hips), out = vec2_norm(vec2_sub(him, level(she->hips)));
        tale->dash_from = level(she->hips);
        tale->dash_to = vec2_add(him, vec2_scale(out, DASH_BEYOND_M));
        tale->dash_by = vec2_add(him, vec2_scale((Vec2){ -out.y, out.x }, DASH_ASIDE_M));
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
        sign(tale, SIGN_STREAK, was, (Vec3){ at.x, at.y, was.z }, 1);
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

/* One finds her, then the other. */
/* He goes to where his sword stands and pulls it out; true while he is at it. */
static bool fetches_sword(const Telling *t, BanditKind kind) {
    const Fighter *f = man(t, kind);
    if (f->sword.where == SWORD_IN_HANDS) {
        return f->phase != PHASE_GUARD;
    }
    const Vec2 hilt = level(f->sword.pose.guard), off = vec2_sub(hilt, level(f->hips));
    const float far_m = goes_to(t, kind, vec2_sub(hilt, vec2_scale(vec2_norm(off), 0.40f)), 1.5f);
    FighterWish *wish = &t->wish[t->tale->of[kind]];
    wish->at = -1;
    wish->face_rad = atan2f(off.y, off.x);
    if (far_m < 0.12f) {
        fight_take(t->fight, t->tale->of[kind]);
    }
    return true;
}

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
    if (tale->beat_s > SECOND_FINDS_S + 0.9f) {
        /* from now on her place is here; she turns to the two, the heavy one comes round */
        const Fighter *she = &t->fight->all[tale->of[SHE]];
        tale->place = level(she->hips);
        tale->way = vec2_norm(vec2_sub(
            vec2_lerp(level(man(t, BANDIT_THROWER)->hips), level(man(t, BANDIT_QUICK)->hips), 0.5f),
            tale->place));
        hold(tale, &AT_REST, 1.2f);
        next(tale, BEAT_GATHER);
    }
}

/* in a half circle before her, so that every blade crosses hers and none falls along it */
static Vec2 around_her(const FightTale *tale, int32_t kind, float far_m) {
    static const float SIDE_RAD[BANDIT_KINDS] = { -HALF_RING_RAD, HALF_RING_RAD, 0 };
    return beside_her(tale, far_m * cosf(SIDE_RAD[kind]), far_m * sinf(SIDE_RAD[kind]));
}

/* They have understood that one alone, or two, will not do. */
static void gather(const Telling *t) {
    FightTale *tale = t->tale;
    float most_m = 0;
    for (int32_t kind = 0; kind < BANDIT_KINDS; kind++) {
        const Fighter *f = man(t, (BanditKind)kind);
        if (f->phase == PHASE_FALLS || fetches_sword(t, (BanditKind)kind)) {
            most_m = 9;
            continue;
        }
        const float mps = kind == BANDIT_HEAVY ? COMES_BACK_MPS : 1.2f;
        Vec2 to = around_her(tale, kind, GATHERS_M);
        const bool is_behind = vec2_dot(vec2_sub(level(f->hips), tale->place), tale->way) < 0;
        if (is_behind) { /* round her, not through her */
            to = beside_her(tale, 0.3f, kind == BANDIT_THROWER ? -GATHERS_M : GATHERS_M);
        }
        most_m = fmaxf(most_m,
                       goes_to(t, (BanditKind)kind, to, mps) + (is_behind || !stands(f) ? 9 : 0));
        t->wish[tale->of[kind]].looks = true; /* wherever he walks, his eyes stay on her */
        t->wish[tale->of[kind]].looks_at = tale->of[SHE];
        t->wish[tale->of[kind]].posture = POSTURE_HIGH;
    }
    FighterWish *hers = &t->wish[tale->of[SHE]];
    hers->face_rad = atan2f(tale->way.y, tale->way.x);
    hers->looks = true;
    hers->looks_at = tale->of[tale->beat_s < 1.5f ? BANDIT_THROWER : BANDIT_QUICK];
    if (most_m < 0.35f || tale->beat_s > GATHERS_MOST_S) {
        tale->place = level(t->fight->all[tale->of[SHE]].hips); /* she has turned about */
        next(tale, BEAT_ALL_COME);
    }
}

/* All three raise their swords; the blows fall as one, on one blade. */
static void all_come(const Telling *t) {
    /* each his own place on her blade */
    static const float ALONG_M[BANDIT_KINDS] = { -0.20f, 0.24f, 0.02f };
    static const float CUTS_M[BANDIT_KINDS] = { 0.95f, 1.20f, 0.74f };
    FightTale *tale = t->tale;
    int32_t wound = 0, pressed = 0;
    for (int32_t kind = 0; kind < BANDIT_KINDS; kind++) {
        const Fighter *f = man(t, (BanditKind)kind);
        FighterWish *wish = &t->wish[tale->of[kind]];
        const float lacks_m =
            goes_to(t, (BanditKind)kind, around_her(tale, kind, CUTS_M[kind]), INTO_MPS);
        wish->at = tale->of[SHE];
        wish->aims = true;
        wish->aim = beside_her(tale, HER_BLADE_M, ALONG_M[kind]);
        wish->posture = POSTURE_HIGH;
        wish->hurry = 1;
        wish->holds = !tale->falls_now;
        if (f->phase != PHASE_GUARD) {
            wish->go_mps = (Vec2){ 0, 0 };
        } else if (!tale->falls_now && stands(f) &&
                   (lacks_m < 0.17f || tale->beat_s > WALKS_MOST_S)) {
            wish->move = MOVE_CUT_DOWN;
        }
        wound += is_wound(f);
        pressed += f->pressed;
    }
    t->wish[tale->of[SHE]].face_rad = atan2f(tale->way.y, tale->way.x);
    tale->eyes = clampf((float)wound / 3, 0, 1);
    if (wound == BANDIT_KINDS && !tale->falls_now) {
        if (tale->ready_s <= 0) {
            hold(tale, &STOPS_ALL,
                 0.16f); /* three swords stand in the air, and hers lies over her */
        }
        tale->ready_s += t->dt_s;
        if (tale->ready_s > READY_S) {
            tale->falls_now = true;
            tale->beat_s = 0;
        }
    }
    if (tale->falls_now && (pressed == BANDIT_KINDS || tale->beat_s > 0.5f)) {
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
        const Vec2 out = vec2_norm(vec2_sub(level(man(t, (BanditKind)kind)->hips), level(her)));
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
    const Fighter *heavy = man(&t, BANDIT_HEAVY);
    if (heavy->phase == PHASE_FALLS && heavy->fall.rests && tale->beat >= BEAT_BOTH_COME &&
        tale->beat <= BEAT_GATHER) {
        fight_rise(fight, tale->of[BANDIT_HEAVY], terrain, 2);
    }
    if ((tale->beat == BEAT_BOTH_COME || tale->beat == BEAT_GONE) &&
        heavy->phase != PHASE_FALLS) { /* far from them, while they are at her */
        fetches_sword(&t, BANDIT_HEAVY);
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
