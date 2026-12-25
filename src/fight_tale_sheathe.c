/* She has landed with her back to them. Nothing moves; then she stands up, draws the blade through
 * the crook of her left hand, and slides it home. All of it slowly, but for the last inch. */
#include "fight_telling.h"

#define STILL_S 1.5f
#define SWINGS_OUT_S 0.45f
#define TIME_COMES_BACK_S 1.2f
#define EYES_FADE_PER_S 1.2f
/* she wipes it */
#define STANDS_UP_S 0.95f
#define WIPES_FROM_S 1.0f
#define WIPES_S 1.2f
#define WIPED_S 2.35f
#define WIPE_FROM_M 0.30f /* along the blade, from the guard */
#define WIPE_TO_M 0.64f
#define HAND_COMES_S 0.7f
#define FLAT_OFF_M 0.02f /* her palm beside the blade */
/* she puts it away */
#define TO_SHEATH_S 0.95f
#define SLIDES_FROM_S 1.05f
#define SLIDES_S 1.55f
#define WAITS_AT_M 0.045f /* so much of it still shows */
#define WAITS_S 0.6f
#define CLICKS_IN_S 0.05f
#define HAND_LEAVES_S 0.9f
#define MOUTH_HAND_M 0.03f /* her left hand, down the sheath from its mouth */
#define DUST_AFTER_S 0.45f /* their bodies are down */
#define DUST_HARD 0.45f

/* deep in her knees, the blade out to her right */
static const MovePose LOW = { { 0.14f, -0.56f, -0.44f },
                              { 0.02f, -0.98f, -0.20f },
                              { -0.98f, -0.02f, 0.10f },
                              0,
                              -0.20f,
                              0.35f,
                              0.42f };
/* level before her, the point to her left, the edge away from her */
static const MovePose BEFORE_HER = {
    { 0.37f, -0.20f, -0.38f }, { 0.22f, 0.97f, 0.10f }, { 0.97f, -0.22f, 0.05f }, 0, 0.10f, 0.03f, 0
};
/* drawn out to her right through her hand */
static const MovePose DRAWN = { { 0.38f, -0.42f, -0.36f },
                                { 0.22f, 0.97f, 0.06f },
                                { 0.97f, -0.22f, 0.05f },
                                0,
                                -0.15f,
                                0.02f,
                                0 };
/* her trunk as she puts it away; the sword goes by its sheath */
static const MovePose PUTS_AWAY = { { 0.42f, -0.10f, -0.36f },
                                    { -0.60f, 0.70f, -0.35f },
                                    { 0.60f, 0.70f, 0.20f },
                                    0.17f,
                                    0.31f,
                                    0.05f,
                                    0.03f };
static const MovePose STANDS = {
    { 0.14f, 0.02f, -0.50f }, { -0.78f, 0.12f, -0.62f }, { -0.6f, 0, 0.78f }, 0, 0.03f, 0, 0
};

static float smooth(float from_s, float to_s, float is_s) {
    const float share = clampf((is_s - from_s) / (to_s - from_s), 0, 1);
    return share * share * (3 - 2 * share);
}

static Vec3 on_blade(const Fighter *she, float from_guard_m) {
    const KatanaPose *sword = &she->sword.pose;
    return vec3_add(vec3_add(sword->guard, vec3_scale(sword->axes.fwd, from_guard_m)),
                    vec3_scale(sword->axes.up, -FLAT_OFF_M));
}

void tale_landed(const Telling *t) {
    FightTale *tale = t->tale;
    tale_they_stand(t);
    tale_she_faces_them(t); /* the way she flew: away from them */
    tale->slow *= fmaxf(1 - 3 * t->dt_s / TIME_COMES_BACK_S, 0);
    tale->eyes = fmaxf(tale->eyes - EYES_FADE_PER_S * t->dt_s, 0);
    if (tale->beat_s <= t->dt_s) {
        tale_hold(tale, &LOW, SWINGS_OUT_S);
    }
    if (tale->beat_s > STILL_S) {
        tale_hold(tale, &BEFORE_HER, STANDS_UP_S);
        tale_next(tale, BEAT_WIPES);
    }
}

void tale_wipes(const Telling *t) {
    FightTale *tale = t->tale;
    FighterWish *hers = tale_wish(t, TALE_SHE);
    const float is_s = tale->beat_s;
    tale_they_stand(t);
    tale_she_faces_them(t);
    tale->slow = tale->eyes = 0;
    hers->left_goes = smooth(WIPES_FROM_S - HAND_COMES_S, WIPES_FROM_S, is_s);
    hers->left_at =
        on_blade(tale_her(t),
                 lerpf(WIPE_FROM_M, WIPE_TO_M, smooth(WIPES_FROM_S, WIPES_FROM_S + WIPES_S, is_s)));
    if (is_s >= WIPES_FROM_S && is_s - t->dt_s < WIPES_FROM_S) {
        tale_hold(tale, &DRAWN, WIPES_S);
    }
    if (is_s > WIPED_S) {
        tale_hold(tale, &PUTS_AWAY, TO_SHEATH_S);
        tale_next(tale, BEAT_SHEATHES);
    }
}

/* metres of it still out */
static float out_m(const Fighter *she, float is_s) {
    const float slides_to_s = SLIDES_FROM_S + SLIDES_S, clicks_s = slides_to_s + WAITS_S;
    const float slid =
        lerpf(she->make.blade_m, WAITS_AT_M, smooth(SLIDES_FROM_S, slides_to_s, is_s));
    return slid * (1 - clampf((is_s - clicks_s) / CLICKS_IN_S, 0, 1));
}

static void her_hands(const Telling *t, float is_s) {
    const Fighter *she = tale_her(t);
    FighterWish *hers = tale_wish(t, TALE_SHE);
    const float slides_to_s = SLIDES_FROM_S + SLIDES_S;
    hers->to_sheath = smooth(0, TO_SHEATH_S, is_s);
    hers->out_m = out_m(she, is_s);
    hers->sheath_turn = smooth(0, TO_SHEATH_S, is_s) *
                        (1 - smooth(SLIDES_FROM_S + 0.4f * SLIDES_S, slides_to_s, is_s));
    const Sheath sheath = fighter_sheath(she);
    hers->left_goes = 1;
    hers->left_at = vec3_lerp(on_blade(she, WIPE_TO_M),
                              vec3_add(sheath.mouth, vec3_scale(sheath.to_tip, MOUTH_HAND_M)),
                              smooth(0, HAND_LEAVES_S, is_s));
}

void tale_sheathes(const Telling *t) {
    FightTale *tale = t->tale;
    tale_they_stand(t);
    tale_she_faces_them(t);
    her_hands(t, tale->beat_s);
    if (tale->beat_s > SLIDES_FROM_S && tale->beat_s - t->dt_s <= SLIDES_FROM_S) {
        tale_hold(tale, &STANDS, SLIDES_S);
    }
    if (tale_wish(t, TALE_SHE)->out_m <= 0) {
        for (int32_t kind = 0; kind < BANDIT_KINDS; kind++) {
            tale_man(t, kind)->poise = 0; /* and they fall */
        }
        tale_next(tale, BEAT_ALL_FALL);
    }
}

void tale_all_fall(const Telling *t) {
    FightTale *tale = t->tale;
    tale_she_faces_them(t);
    her_hands(t, INFINITY);
    if (tale->beat_s >= DUST_AFTER_S && tale->beat_s - t->dt_s < DUST_AFTER_S) {
        const Vec3 at = tale_man(t, BANDIT_HEAVY)->body.joint[JOINT_PELVIS];
        tale_sign(tale, SIGN_RING, at, at, DUST_HARD);
    }
}
