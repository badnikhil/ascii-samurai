/* The first part: they come, the heavy one alone rushes at her, one hand stops him and he is thrown
 * by his own force. */
#include "fight_telling.h"

/* where they wait while he goes */
#define THROWER_AHEAD_M 0.9f
#define THROWER_ASIDE_M 3.3f
#define QUICK_WAITS_M 3.4f
#define RUSH_FROM_M 5.6f
#define COMES_MPS 1.1f
#define THEY_ARE_THERE_M 0.8f
#define HE_IS_THERE_M 0.4f
#define COMES_LEAST_S 1
#define COMES_MOST_S 16.0f /* nobody waits for ever for a man who cannot come */
/* his blow, and her hand */
#define RUSH_BLOW_S 0.60f   /* from its beginning to where it lands, running */
#define GUARDS_LATE_S 0.05f /* before he cuts: not before it must be */
#define GUARDS_IN_S 0.13f
#define SHOVES_MPS 0.8f /* in vain */
#define PRESSES_S 0.60f
#define TURNS_IN_S 0.17f
#define LETS_GO_S 0.06f    /* after her wrist has begun to turn */
#define IS_UP_M 0.2f       /* her guard, over the middle of her shoulders */
#define ASIDE_RAD (-0.45f) /* he does not lie in the way of the others */
#define FLIES_MPS 5.0f
#define FLIES_UP_MPS 3.7f
#define SOMERSAULT_RADPS 1.3f
#define SPIN_RADPS 0.5f
#define RING_HARD 0.8f
#define THROWN_S 0.45f
#define LOWERS_IN_S 0.7f
#define SEES_FEAR 0.5f
/* he comes back */
#define LIES_UNDER_M 0.35f
#define SLIDES_MPS 2.5f /* slower than this the sword leaves his hand */
#define SLIDES_S 0.2f   /* so long he slides on */
#define STICKS_FROM_M 0.75f
#define STICKS_ASIDE_RAD 0.6f
#define STICKS_IN_S 0.7f
#define RESTS_MPS 0.3f
#define RISES_IN_S 1.6f

/* across before and over her: there his blade ends */
static const MovePose STOPS = { { 0.44f, -0.34f, 0.30f },
                                { 0.12f, 0.97f, 0.20f },
                                { 0.45f, -0.20f, 0.87f },
                                0.04f,
                                -0.10f,
                                0.02f,
                                0 };
/* the wrist and the shoulder go through him, half an arm's length */
static const MovePose TURNS = { { 0.62f, -0.10f, 0.10f },
                                { 0.88f, 0.42f, 0.22f },
                                { 0.40f, -0.85f, 0.10f },
                                0.18f,
                                0.42f,
                                0.12f,
                                0.03f };

static void they_watch(const Telling *t, float fear);
static void throw_him(const Telling *t);
static void lose_sword(const Telling *t, Vec2 at, Vec2 slides_mps);

void tale_they_come(const Telling *t) {
    FightTale *tale = t->tale;
    const float thrower_m = tale_goes_to(
        t, BANDIT_THROWER, tale_beside_her(tale, THROWER_AHEAD_M, THROWER_ASIDE_M), COMES_MPS);
    const float quick_m =
        tale_goes_to(t, BANDIT_QUICK, tale_quick_from(tale, QUICK_WAITS_M), COMES_MPS);
    const float heavy_m =
        tale_goes_to(t, BANDIT_HEAVY, tale_beside_her(tale, RUSH_FROM_M, 0), COMES_MPS);
    tale_wish(t, BANDIT_HEAVY)->posture = POSTURE_HIGH;
    const bool are_there = fmaxf(thrower_m, quick_m) < THEY_ARE_THERE_M &&
                           heavy_m < HE_IS_THERE_M && tale->beat_s > COMES_LEAST_S;
    if (are_there || tale->beat_s > COMES_MOST_S) {
        tale_next(tale, BEAT_HE_RUSHES);
    }
}

void tale_he_rushes(const Telling *t) {
    FightTale *tale = t->tale;
    const Fighter *heavy = tale_man(t, BANDIT_HEAVY), *she = tale_her(t);
    FighterWish *wish = tale_wish(t, BANDIT_HEAVY);
    (void)tale_goes_to(t, BANDIT_HEAVY, tale->place, TALE_RUSH_MPS);
    wish->at = tale->of[TALE_SHE]; /* he sees nothing but her */
    wish->hurry = 1;
    wish->posture = POSTURE_HIGH;
    const float far_m = vec2_len(vec2_sub(tale_level(heavy->hips), tale_level(she->hips)));
    if (heavy->phase == PHASE_GUARD &&
        far_m < fighter_reach_m(heavy) + RUSH_BLOW_S * TALE_RUSH_MPS) {
        wish->move = MOVE_CUT_DOWN;
    }
    if (heavy->phase == PHASE_WIND_UP) {
        tale->eyes = heavy->phase_s / heavy->phase_long_s;
        if (heavy->phase_long_s - heavy->phase_s < GUARDS_LATE_S && tale->holds.guard.z < 0) {
            tale_hold(tale, &STOPS, GUARDS_IN_S);
        }
    }
    if (heavy->pressed) {
        tale_next(tale, BEAT_STOPPED);
        tale_sign(tale, SIGN_CRACK, she->hips, she->hips, 1);
    }
}

void tale_stopped(const Telling *t) {
    FightTale *tale = t->tale;
    tale->eyes = 1;
    they_watch(t, SEES_FEAR);
    tale_wish(t, BANDIT_HEAVY)->go_mps = vec2_scale(tale->way, -SHOVES_MPS);
    tale_wish(t, BANDIT_HEAVY)->hurry = 1;
    if (tale->beat_s > PRESSES_S && tale->holds.guard.z > IS_UP_M) {
        tale_hold(tale, &TURNS, TURNS_IN_S);
    }
    if (tale->beat_s > PRESSES_S + LETS_GO_S) {
        throw_him(t);
        tale_next(tale, BEAT_THROWN);
    }
}

static void throw_him(const Telling *t) {
    const Vec2 way = vec2_rot(t->tale->way, ASIDE_RAD);
    const Vec3 her = tale_her(t)->hips;
    fight_throw(t->fight, t->tale->of[BANDIT_HEAVY],
                (Vec3){ FLIES_MPS * way.x, FLIES_MPS * way.y, FLIES_UP_MPS },
                (Vec3){ -SOMERSAULT_RADPS * way.y, SOMERSAULT_RADPS * way.x, SPIN_RADPS });
    tale_sign(t->tale, SIGN_RING, her, her, RING_HARD);
}

void tale_thrown(const Telling *t) {
    FightTale *tale = t->tale;
    tale->eyes = fmaxf(1 - tale->beat_s, 0);
    they_watch(t, 1);
    if (tale->beat_s > THROWN_S) {
        tale_hold(tale, &TALE_AT_REST, LOWERS_IN_S);
        tale_next(tale, BEAT_STILL);
    }
}

/* the other two */
static void they_watch(const Telling *t, float fear) {
    const BanditKind kinds[2] = { BANDIT_THROWER, BANDIT_QUICK };
    for (int32_t i = 0; i < 2; i++) {
        FighterWish *wish = tale_wish(t, kinds[i]);
        wish->fear = fear;
        wish->posture = POSTURE_MIDDLE;
    }
}

/* The ground knocks the sword out of his hand, it whirls up and stands beside him; he gets up at
 * once and takes it. */
void tale_first_man_returns(const Telling *t) {
    const int32_t which = t->tale->of[BANDIT_HEAVY];
    const Fighter *f = &t->fight->all[which];
    if (f->phase != PHASE_FALLS) {
        if (t->tale->beat >= BEAT_STILL) {
            (void)tale_fetches_sword(t, BANDIT_HEAVY);
        }
        return;
    }
    /* f->hips stand still while he falls */
    const Vec3 at = f->body.joint[JOINT_PELVIS];
    const Vec2 mps = vec2_scale(tale_level(vec3_sub(at, f->body.prev[JOINT_PELVIS])), 1 / t->dt_s);
    if (at.z - terrain_height(t->terrain, at.x, at.y) > LIES_UNDER_M || f->rises) {
        return;
    }
    if (f->sword.where == SWORD_IN_HANDS && vec2_len(mps) < SLIDES_MPS) {
        lose_sword(t, tale_level(at), mps);
    }
    if (vec2_len(mps) < RESTS_MPS && f->sword.where != SWORD_IN_HANDS) {
        fight_rise(t->fight, which, t->terrain, RISES_IN_S);
    }
}

static void lose_sword(const Telling *t, Vec2 at, Vec2 slides_mps) {
    const Vec2 lies = vec2_add(at, vec2_scale(slides_mps, SLIDES_S));
    const Vec2 to_her = vec2_norm(vec2_sub(t->tale->place, lies));
    const Vec2 sticks =
        vec2_add(lies, vec2_scale(vec2_rot(to_her, STICKS_ASIDE_RAD), STICKS_FROM_M));
    const float z = terrain_height(t->terrain, sticks.x, sticks.y);
    fight_disarm(t->fight, t->tale->of[BANDIT_HEAVY], (Vec3){ sticks.x, sticks.y, z }, STICKS_IN_S);
}
