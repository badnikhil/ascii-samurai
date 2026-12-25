#include "fight_tale.h"

#include <string.h>

#include "hash.h"
#include "hero_hat.h"
#include "hero_sword.h"

#define SHE BANDIT_KINDS
#define COME_FROM_M 9.0f
#define WAITS_AT_M 2.7f /* to the side; and ahead: the other two give the heavy one room */
#define WAITS_AHEAD_M 2.4f
#define DIFFERS_M 0.35f
#define COMES_MPS 1.1f
#define LOOKS_AHEAD_M 0.40f
#define RUSH_MPS 3.5f
#define RUSH_FROM_M 6.0f
#define RUSH_BLOW_S 0.60f /* from the beginning of his blow to where it lands, running */
#define PRESSES_S 0.60f
#define THROWN_ASIDE_RAD (-0.45f)
#define STILL_S 0.5f
#define STILL_MOST_S 6.0f
#define THROWER_FROM_M 2.0f /* there they stop, one breath long, and then come in together */
#define QUICK_FROM_M 1.9f
#define STILL_OVER_M 0.16f /* the other blade over his when he goes on */
#define LIES_ACROSS 0.96f  /* so nearly at the other his blade points */
#define BREATH_S 4.2f
#define INTO_MPS 1.5f
#define COMES_IN_M 0.25f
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
    if (far_m > LOOKS_AHEAD_M) { /* whoever has far to go looks where he goes */
        wish->at = -1;
        wish->face_rad = atan2f(off.y, off.x);
    }
    wish->go_mps =
        far_m < 0.12f ? (Vec2){ 0, 0 } : vec2_scale(off, clampf(3 * far_m, 0.7f, mps) / far_m);
    wish->hurry = mps > 1 ? 1 : 0.2f;
    return far_m;
}

static Vec2 beside_her(const FightTale *tale, float ahead_m, float left_m) {
    const Vec2 left = { -tale->way.y, tale->way.x };
    return vec2_add(tale->place,
                    vec2_add(vec2_scale(tale->way, ahead_m), vec2_scale(left, left_m)));
}

static void sign(FightTale *tale, TaleSignKind kind, Vec3 at, Vec3 to, float hard) {
    tale->sign = (TaleSign){ kind, at, to, hard };
}

static void they_come(const Telling *t) {
    FightTale *tale = t->tale;
    const float thrower_m =
        goes_to(t, BANDIT_THROWER, beside_her(tale, WAITS_AHEAD_M, WAITS_AT_M), COMES_MPS);
    const float quick_m = goes_to(
        t, BANDIT_QUICK, beside_her(tale, -0.6f * WAITS_AHEAD_M, -1.1f * WAITS_AT_M), COMES_MPS);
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

static void stopped(const Telling *t) {
    FightTale *tale = t->tale;
    tale->eyes = 1;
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
        sign(tale, SIGN_RING, her, her, 0.8f);
        next(tale, BEAT_THROWN);
    }
}

static void thrown(const Telling *t) {
    FightTale *tale = t->tale;
    tale->eyes = fmaxf(1 - tale->beat_s, 0);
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
                        : goes_to(t, BANDIT_QUICK, beside_her(tale, -QUICK_FROM_M, -0.05f), 1.1f);
    t->wish[tale->of[BANDIT_THROWER]].posture = POSTURE_HIGH;
    if (tale->beat_s > STILL_S && ((a < 0.35f && b < 0.35f) || tale->beat_s > STILL_MOST_S)) {
        next(tale, BEAT_BOTH_COME);
    }
}

static float blow_s(const Fighter *f, FighterMove move) { /* from its beginning to where it lands */
    return (move_phase_s(move, PHASE_WIND_UP) + move_phase_s(move, PHASE_CUT)) / f->make.quick;
}

/* a cut that means it goes through her */
static Vec2 beyond_her(const Telling *t, BanditKind kind) {
    const Vec2 way = vec2_norm(vec2_sub(t->tale->place, level(man(t, kind)->hips)));
    return vec2_add(t->tale->place, vec2_scale(way, BEYOND_M));
}

/* From where he stands until his blow lands, coming in at INTO_MPS: the cut begins COMES_IN_M
 * before his blade reaches her. */
static float lands_in_s(const Telling *t, BanditKind kind, FighterMove move, float *walks_m) {
    const Fighter *f = man(t, kind);
    const float far_m = vec2_len(vec2_sub(t->tale->place, level(f->hips)));
    *walks_m = fmaxf(far_m - fighter_reach_m(f) - COMES_IN_M, 0);
    if (f->phase == PHASE_WIND_UP) { /* he is at it already */
        return (f->phase_long_s - f->phase_s + move_phase_s(move, PHASE_CUT)) / f->make.quick;
    }
    return *walks_m / INTO_MPS + blow_s(f, move);
}

/* Both at the place where she stands, so that both blows land at the same moment. */
static void both_come(const Telling *t) {
    FightTale *tale = t->tale;
    const BanditKind kinds[2] = { BANDIT_THROWER, BANDIT_QUICK };
    const FighterMove moves[2] = { MOVE_CUT_DOWN, MOVE_CUT_ACROSS };
    float before_cut_s[2], lands_s[2], walks_m[2];
    for (int32_t i = 0; i < 2; i++) {
        lands_s[i] = lands_in_s(t, kinds[i], moves[i], &walks_m[i]);
    }
    for (int32_t i = 0; i < 2; i++) {
        const Fighter *f = man(t, kinds[i]);
        FighterWish *wish = &t->wish[tale->of[kinds[i]]];
        wish->aims = true;
        wish->aim = beyond_her(t, kinds[i]);
        wish->posture = POSTURE_HIGH;
        before_cut_s[i] = f->phase == PHASE_WIND_UP ? (f->phase_long_s - f->phase_s) / f->make.quick
                          : f->phase == PHASE_CUT   ? 0
                                                    : 1;
        const float other_s = lands_s[1 - i];
        if (f->phase != PHASE_GUARD || tale->beat_s < 0.3f || lands_s[i] < other_s - 0.02f) {
            continue; /* the one whose way is longer sets out first */
        }
        if (walks_m[i] > 0.05f) {
            wish->go_mps = vec2_scale(vec2_norm(vec2_sub(tale->place, level(f->hips))), INTO_MPS);
            wish->hurry = 1;
        } else {
            wish->move = moves[i];
        }
    }
    const float soon_s = fminf(before_cut_s[0], before_cut_s[1]);
    tale->eyes = clampf(1 - soon_s / 0.3f, 0, 1);
    tale->slow = soon_s < 0.06f ? SLOWS : 0; /* time stands nearly still */
    if (soon_s <= 0) {
        const Fighter *she = &t->fight->all[tale->of[SHE]];
        const Vec2 him = level(man(t, BANDIT_THROWER)->hips);
        tale->dash_from = level(she->hips);
        const Vec2 out = vec2_norm(vec2_sub(him, tale->dash_from));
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
    /* the level blade waits for the one from above, by a hair */
    const Fighter *quick = man(t, BANDIT_QUICK), *other = man(t, BANDIT_THROWER);
    const Vec2 at_him = vec2_norm(vec2_sub(level(other->hips), level(quick->hips)));
    const Vec3 lies = quick->sword.pose.axes.fwd;
    const Vec3 point = vec3_add(other->sword.pose.guard,
                                vec3_scale(other->sword.pose.axes.fwd, 0.8f * other->make.blade_m));
    const bool cuts = other->phase == PHASE_CUT || other->phase == PHASE_THROUGH;
    tale->quick_waits = cuts && lies.x * at_him.x + lies.y * at_him.y > LIES_ACROSS &&
                        point.z > quick->sword.pose.guard.z + STILL_OVER_M;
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
    if (share > 1 && tale->beat_s > waits_s + DASH_S + 1.0f) {
        next(tale, BEAT_BEHIND_THEM);
    }
}

/* What she did in passing arrives: a push from where she went. */
static void behind_them(const Telling *t) {
    FightTale *tale = t->tale;
    tale->eyes = fmaxf(1 - tale->beat_s, 0);
    if (tale->beat_s <= t->dt_s) {
        const Vec3 her = t->fight->all[tale->of[SHE]].hips;
        const Vec2 a = vec2_norm(vec2_sub(level(man(t, BANDIT_THROWER)->hips), level(her)));
        fight_push(t->fight, tale->of[BANDIT_THROWER], vec2_scale(a, 1.7f));
        fight_push(t->fight, tale->of[BANDIT_QUICK], vec2_scale(a, 1.7f));
        sign(tale, SIGN_RING, her, her, 0.4f);
        hold(tale, &AT_REST, 0.8f);
    }
}

void fight_tale_step(FightTale *tale, Fight *fight, const Terrain *terrain, FighterWish wish[],
                     float dt_s) {
    static void (*const TELL[BEAT_COUNT])(const Telling *) = {
        they_come, he_rushes, stopped, thrown, still, both_come, gone, behind_them,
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
    if (heavy->phase == PHASE_FALLS && heavy->fall.rests && tale->beat == BEAT_GONE) {
        fight_rise(fight, tale->of[BANDIT_HEAVY], terrain, 2);
    }
    TELL[tale->beat](&t);
    for (int32_t kind = 0; kind < BANDIT_KINDS; kind++) {
        const bool waits = kind == BANDIT_QUICK && tale->quick_waits;
        wish[tale->of[kind]].slow = waits ? fmaxf(tale->slow, 0.93f) : tale->slow;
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
