/* The third part: all three, from front left, front and front right. Three blades fall on her one;
 * the ground breaks, she does not, and a ring of force throws them where they came from. */
#include "fight_telling.h"

/* they gather */
#define GATHERS_M 1.75f
#define THROWER_BACK_MPS 1.1f
#define QUICK_ROUND_MPS 2.2f
#define TURNS_S 0.4f
#define WAITS_MOST_S 3.0f /* for the heavy one; then the two do it without him */
/* the blow */
#define ALONE_S 1.6f
#define RUNS_MOST_S 4.5f
#define CLOSES_MPS 1.6f
#define HER_BLADE_M 0.42f /* so far before her it lies */
#define GUARDS_BEFORE_S 0.68f
#define BRINGS_UP_S 0.10f
#define STOPS_IN_S 0.10f
#define EYES_BEFORE_S 1.4f
#define MISSED_S 0.3f
#define LEANS_IN 0.6f /* from his hands towards her */
/* the ring */
#define RING_REACHES_M 3.5f
#define FLIES_UP_MPS 3.8f
#define SOMERSAULT_RADPS 1.4f
#define SPIN_RADPS 0.6f
#define EYES_FADE_PER_S 0.5f
#define STANDS_SO_S 0.8f
#define LOWERS_IN_S 1.4f

/* each man's part; the heavy one runs straight in, last */
typedef struct {
    float side_rad;    /* from the middle, to her left */
    float cuts_from_m; /* from her */
    float along_m;     /* his place on her blade, from its middle */
    float before_s;    /* the heavy one */
    float flies_mps;
} Part;
static const Part PART[BANDIT_KINDS] = {
    [BANDIT_THROWER] = { 0.75f, 1.20f, 0.16f, 0.17f, 7.4f },
    [BANDIT_HEAVY] = { 0, 0, 0, 0, 6.6f },
    [BANDIT_QUICK] = { -0.52f, 0.88f, -0.14f, 0.34f, 8.2f },
};

/* on the way up: clear of her own knee */
static const MovePose BRINGS_UP = {
    { 0.40f, -0.32f, -0.05f }, { 0.95f, 0.10f, 0.30f }, { -0.30f, 0, 0.95f }, 0, 0, 0, 0
};
/* against three: flat before her brow, low enough for the smallest of them */
static const MovePose STOPS_ALL = {
    { 0.36f, -0.44f, 0.34f }, { 0.10f, 0.98f, 0.10f }, { 0, -0.10f, 0.99f }, 0, 0, 0, 0.02f
};

static Vec2 before_her(const FightTale *tale, BanditKind kind, float far_m);
static float great_blow_in_s(const Telling *t);
static void strikes_before(const Telling *t, BanditKind kind, float lands_s);
static void raise_her_blade(FightTale *tale, float lands_s);
static void see_it_land(const Telling *t, float lands_s);
static void throw_all(const Telling *t);

/* The two get their distance back; the heavy one is on his way with his sword. */
void tale_gather(const Telling *t) {
    static const float MPS[BANDIT_KINDS] = { [BANDIT_THROWER] = THROWER_BACK_MPS,
                                             [BANDIT_QUICK] = QUICK_ROUND_MPS };
    const BanditKind kinds[2] = { BANDIT_THROWER, BANDIT_QUICK };
    FightTale *tale = t->tale;
    for (int32_t i = 0; i < 2; i++) {
        FighterWish *wish = tale_wish(t, kinds[i]);
        (void)tale_goes_to(t, kinds[i], before_her(tale, kinds[i], GATHERS_M), MPS[kinds[i]]);
        wish->at = tale->of[TALE_SHE];
        wish->hurry = 1;
        wish->posture = POSTURE_HIGH;
    }
    tale_she_faces_them(t);
    tale_wish(t, TALE_SHE)->looks = true;
    tale_wish(t, TALE_SHE)->looks_at = tale->of[BANDIT_HEAVY];
    const Fighter *heavy = tale_man(t, BANDIT_HEAVY);
    const bool comes = heavy->phase == PHASE_GUARD && heavy->sword.where == SWORD_IN_HANDS;
    if (tale->beat_s > TURNS_S && (comes || tale->beat_s > WAITS_MOST_S)) {
        tale->alone = !comes;
        tale->place = tale_level(tale_her(t)->hips); /* she has turned about */
        tale_next(tale, BEAT_ALL_COME);
    }
}

/* every blade crosses hers and has its own place on it */
static Vec2 before_her(const FightTale *tale, BanditKind kind, float far_m) {
    const float side_rad = PART[kind].side_rad;
    return tale_beside_her(tale, far_m * cosf(side_rad), far_m * sinf(side_rad));
}

/* The heavy one runs in; the other two strike just before him: one, two, and all his weight. */
void tale_all_come(const Telling *t) {
    FightTale *tale = t->tale;
    if (!tale->guards) { /* she still sets her feet, and they come to where she is */
        tale->place = tale_level(tale_her(t)->hips);
    }
    const float lands_s = great_blow_in_s(t);
    strikes_before(t, BANDIT_THROWER, lands_s);
    strikes_before(t, BANDIT_QUICK, lands_s);
    if (!tale->falls_now && !tale->alone) {
        tale_runs_in(t, BANDIT_HEAVY, MOVE_CUT_DOWN, TALE_RUSH_MPS, tale->place);
    }
    for (int32_t kind = 0; kind < BANDIT_KINDS; kind++) {
        FighterWish *wish = tale_wish(t, kind);
        wish->at = tale->of[TALE_SHE];
        wish->aims = true;
        wish->aim = tale_beside_her(tale, HER_BLADE_M, PART[kind].along_m);
        wish->posture = POSTURE_HIGH;
    }
    tale_she_faces_them(t);
    tale->eyes = clampf(EYES_BEFORE_S - lands_s, 0, 1);
    raise_her_blade(tale, lands_s);
    see_it_land(t, lands_s);
}

static float great_blow_in_s(const Telling *t) {
    const FightTale *tale = t->tale;
    return tale->alone
               ? ALONE_S - tale->beat_s
               : tale_lands_in_s(t, BANDIT_HEAVY, MOVE_CUT_DOWN, TALE_RUSH_MPS, tale->place);
}

/* He stands at his place with his sword raised until it is his turn. */
static void strikes_before(const Telling *t, BanditKind kind, float lands_s) {
    FightTale *tale = t->tale;
    const Fighter *f = tale_man(t, kind);
    FighterWish *wish = tale_wish(t, kind);
    const float left_s = tale->falls_now ? 0 : lands_s - PART[kind].before_s;
    (void)tale_goes_to(t, kind, before_her(tale, kind, PART[kind].cuts_from_m), CLOSES_MPS);
    wish->hurry = 1;
    wish->holds = left_s > move_phase_s(MOVE_CUT_DOWN, PHASE_CUT) / f->make.quick;
    if (f->phase != PHASE_GUARD) {
        wish->go_mps = (Vec2){ 0, 0 };
    } else if (!tale->struck[kind] && left_s < tale_blow_s(f, MOVE_CUT_DOWN)) {
        wish->move = MOVE_CUT_DOWN;
        tale->struck[kind] = true;
    }
}

/* late, and at once: the point ahead first, then across */
static void raise_her_blade(FightTale *tale, float lands_s) {
    if (lands_s < GUARDS_BEFORE_S && !tale->guards) {
        tale->guards = true;
        tale_hold(tale, &BRINGS_UP, BRINGS_UP_S);
    } else if (tale->guards && tale->holds.guard.z < 0 && tale->hold_s >= tale->hold_long_s) {
        tale_hold(tale, &STOPS_ALL, STOPS_IN_S);
    }
}

static void see_it_land(const Telling *t, float lands_s) {
    FightTale *tale = t->tale;
    const Fighter *heavy = tale_man(t, BANDIT_HEAVY);
    const bool has_cut =
        tale->alone ? lands_s < 0 : heavy->phase > PHASE_CUT || tale->beat_s > RUNS_MOST_S;
    if (has_cut && !tale->falls_now) {
        tale->falls_now = true;
        tale->beat_s = 0;
    }
    if (heavy->pressed || (tale->falls_now && tale->beat_s > MISSED_S)) {
        const Vec3 her = tale_her(t)->hips;
        tale_sign(tale, SIGN_CRACK, her, her, 1);
        tale_next(tale, BEAT_ALL_ON_HER);
    }
}

void tale_all_on_her(const Telling *t) {
    FightTale *tale = t->tale;
    tale->eyes = 1;
    tale_she_faces_them(t);
    for (int32_t kind = 0; kind < BANDIT_KINDS; kind++) { /* he leans on it */
        FighterWish *wish = tale_wish(t, kind);
        const Vec2 hands = tale_level(tale_man(t, (BanditKind)kind)->sword.pose.guard);
        wish->aims = true;
        wish->aim = vec2_lerp(hands, tale->place, LEANS_IN);
        wish->hurry = 1;
    }
    if (tale->beat_s >= ALL_PRESS_S) {
        throw_all(t);
        tale_next(tale, BEAT_THEY_LIE);
    }
}

static void throw_all(const Telling *t) {
    const Vec3 her = tale_her(t)->hips;
    for (int32_t kind = 0; kind < BANDIT_KINDS; kind++) {
        const Fighter *f = tale_man(t, (BanditKind)kind);
        const Vec2 off = vec2_sub(tale_level(f->hips), tale_level(her)), out = vec2_norm(off);
        if (vec2_len(off) > RING_REACHES_M || f->phase == PHASE_FALLS) {
            continue;
        }
        const float mps = PART[kind].flies_mps;
        fight_throw(t->fight, t->tale->of[kind], (Vec3){ mps * out.x, mps * out.y, FLIES_UP_MPS },
                    (Vec3){ -SOMERSAULT_RADPS * out.y, SOMERSAULT_RADPS * out.x,
                            SPIN_RADPS * (float)(kind - 1) });
    }
    tale_sign(t->tale, SIGN_RING, her, her, 1);
}

void tale_they_lie(const Telling *t) {
    FightTale *tale = t->tale;
    tale->eyes = fmaxf(1 - EYES_FADE_PER_S * tale->beat_s, 0);
    tale_she_faces_them(t);
    if (tale->beat_s > STANDS_SO_S && tale->holds.guard.z > 0) {
        tale_hold(tale, &TALE_AT_REST, LOWERS_IN_S);
    }
}
