/* The end: they get up and come once more, all together. Time slows, she leaps, and one cut goes
 * past all three; then she stands with her back to them, wipes her sword and puts it away, and at
 * the click of her guard they fall. How she does the last is in fight_tale_sheathe.c. */
#include "fight_telling.h"

/* they rise */
#define RISES_IN_S 1.2f
#define RESTS_MPS 0.3f
#define LIES_UNDER_M 0.35f
#define WALKS_MPS 3.2f
#define READY_M 0.5f
#define READY_MOST_S 14.0f /* nobody waits for ever for a man who cannot come */
#define BREATHES_S 0.5f
/* they run, each in his own lane: on her right side as she passes, one after the other */
#define RUNS_MPS 3.5f
#define RUNS_FROM_M 3.7f /* farther off than where the time stands still */
#define RUNS_TO_M (-3.0f)
#define RAISES_AFTER_S 0.35f
#define LEAPS_AT_M 3.1f /* when the first of them is so near */
#define RUSH_MOST_S 3.0f
/* the leap */
#define SLOWS_IN_S 0.30f
#define SLOW_MOST 0.96f
#define CROUCHES_S 0.38f
#define FLIES_S 1.10f
#define LANDS_AHEAD_M 7.0f
#define PASSES_LEFT_M 0.55f
#define PASSES_FROM 0.28f /* of the way: from there on she goes straight past them */
#define RISES_M 0.48f
#define CROUCH_M 0.20f
#define LANDS_LOW_M 0.27f
#define FOLDS_BY 0.25f   /* of the flight: then her legs are as she flies */
#define UNFOLDS_BY 0.75f /* and from then on they reach for the ground */
#define SWINGS_BY 0.22f
#define THROUGH_AT 0.74f
#define EYES_PER_S 4.0f
#define FOLLOWS 0.10f     /* in a step, at first */
#define HIPS_STAND 0.895f /* of standing upright, as on guard */
#define SPEEDS_UP 0.16f   /* of the flight */
#define SLOWS_DOWN 0.34f

typedef struct { /* where he is when the time stands still, from her place */
    float ahead_m, left_m, rises_after_s;
} Lane;
static const Lane LANE[BANDIT_KINDS] = {
    [BANDIT_THROWER] = { 3.1f, -0.28f, 0.0f },
    [BANDIT_HEAVY] = { 4.4f, -0.70f, 0.5f },
    [BANDIT_QUICK] = { 5.6f, -0.35f, 0.25f },
};

static const Vec3 FEET_FLY[SIDE_COUNT] = { { -0.52f, 0.10f, -0.46f }, { 0.26f, -0.10f, -0.42f } };
static const float STANDS_AHEAD_M = 0.225f, STANDS_BESIDE_M = 0.10f; /* as fight_feet_begin */
/* drawn back over her right hip */
static const MovePose GATHERS = { { 0.10f, -0.40f, -0.30f },
                                  { -0.62f, -0.62f, -0.48f },
                                  { 0.35f, -0.70f, 0.60f },
                                  -0.10f,
                                  -0.35f,
                                  0.30f,
                                  0.20f };
/* level out to her right, the edge ahead */
static const MovePose PASSES = { { 0.24f, -0.50f, -0.44f },
                                 { 0.12f, -0.99f, 0.02f },
                                 { 0.99f, 0.12f, 0.05f },
                                 0,
                                 -0.12f,
                                 0.42f,
                                 0 };
/* and through: the point behind her */
static const MovePose IS_THROUGH = { { 0.10f, -0.55f, -0.32f },
                                     { -0.72f, -0.68f, -0.10f },
                                     { 0.68f, -0.72f, 0.10f },
                                     0,
                                     -0.35f,
                                     0.30f,
                                     0.27f };

static bool gets_ready(const Telling *t, BanditKind kind);
static void gets_up(const Telling *t, BanditKind kind);
static void he_runs(const Telling *t, BanditKind kind);
static Vec2 her_way(const FightTale *tale, float share);
static float lands_softly(float t);
static void legs_in_flight(const Fighter *she, FighterWish *wish, float share);

static Vec2 in_lane(const FightTale *tale, BanditKind kind, float ahead_m) {
    return tale_beside_her(tale, LANE[kind].ahead_m + ahead_m, LANE[kind].left_m);
}

void tale_they_rise(const Telling *t) {
    FightTale *tale = t->tale;
    bool all = true;
    for (int32_t kind = 0; kind < BANDIT_KINDS; kind++) {
        all = gets_ready(t, (BanditKind)kind) && all;
    }
    tale->eyes = 0;
    tale_she_faces_them(t);
    tale->stare_s = all ? tale->stare_s + t->dt_s : 0; /* so long they are ready */
    if (tale->stare_s > BREATHES_S || tale->beat_s > READY_MOST_S) {
        tale->place = tale_level(tale_her(t)->hips);
        tale_next(tale, BEAT_LAST_RUSH);
    }
}

/* on his feet, his sword raised, at the beginning of his lane */
static bool gets_ready(const Telling *t, BanditKind kind) {
    const Fighter *f = tale_man(t, kind);
    FighterWish *wish = tale_wish(t, kind);
    wish->posture = POSTURE_HIGH;
    if (f->phase == PHASE_FALLS) {
        if (t->tale->beat_s > LANE[kind].rises_after_s) {
            gets_up(t, kind);
        }
        return false;
    }
    if (f->sword.where != SWORD_IN_HANDS || f->phase != PHASE_GUARD) {
        (void)tale_fetches_sword(t, kind);
        return false;
    }
    const float far_m = tale_goes_to(t, kind, in_lane(t->tale, kind, RUNS_FROM_M), WALKS_MPS);
    return far_m < READY_M;
}

static void gets_up(const Telling *t, BanditKind kind) {
    const Fighter *f = tale_man(t, kind);
    const Vec3 at = f->body.joint[JOINT_PELVIS], was = f->body.prev[JOINT_PELVIS];
    const bool lies = at.z - terrain_height(t->terrain, at.x, at.y) < LIES_UNDER_M;
    if (lies && !f->rises && vec3_len(vec3_sub(at, was)) < RESTS_MPS * t->dt_s) {
        fight_rise(t->fight, t->tale->of[kind], t->terrain, RISES_IN_S);
    }
}

void tale_last_rush(const Telling *t) {
    FightTale *tale = t->tale;
    float nearest_m = INFINITY;
    for (int32_t kind = 0; kind < BANDIT_KINDS; kind++) {
        he_runs(t, (BanditKind)kind);
        const Vec2 off = vec2_sub(tale_level(tale_man(t, kind)->hips), tale->place);
        nearest_m = fminf(nearest_m, vec2_dot(off, tale->way));
    }
    tale_she_faces_them(t);
    if (nearest_m < LEAPS_AT_M || tale->beat_s > RUSH_MOST_S) {
        tale->dash_from = tale->place;
        tale->dash_to = tale_beside_her(tale, LANDS_AHEAD_M, PASSES_LEFT_M);
        tale->dash_from_rad = tale->dash_to_rad = atan2f(tale->way.y, tale->way.x);
        tale_hold(tale, &GATHERS, CROUCHES_S);
        tale_next(tale, BEAT_LEAP);
    }
}

/* His sword is raised for the blow that never comes down. */
static void he_runs(const Telling *t, BanditKind kind) {
    FightTale *tale = t->tale;
    const Fighter *f = tale_man(t, kind);
    FighterWish *wish = tale_wish(t, kind);
    const bool runs = tale->beat <= BEAT_LEAP;
    const Vec2 to = in_lane(tale, kind, RUNS_TO_M - LANE[kind].ahead_m);
    const Vec2 off = vec2_sub(to, tale_level(f->hips));
    wish->at = -1;
    wish->face_rad = runs ? atan2f(off.y, off.x) : f->face_rad;
    wish->go_mps = runs ? vec2_scale(vec2_norm(off), RUNS_MPS) : (Vec2){ 0, 0 };
    wish->hurry = runs ? 1 : 0;
    wish->posture = POSTURE_HIGH;
    wish->holds = true;
    if (f->phase == PHASE_GUARD && (tale->beat_s > RAISES_AFTER_S || !runs)) {
        wish->move = MOVE_CUT_DOWN;
    }
}

void tale_they_stand(const Telling *t) {
    for (int32_t kind = 0; kind < BANDIT_KINDS; kind++) {
        he_runs(t, (BanditKind)kind);
    }
}

void tale_leap(const Telling *t) {
    FightTale *tale = t->tale;
    FighterWish *hers = tale_wish(t, TALE_SHE);
    tale_they_stand(t);
    tale_she_faces_them(t);
    tale->slow = SLOW_MOST * clampf(tale->beat_s / SLOWS_IN_S, 0, 1);
    tale->eyes = clampf(EYES_PER_S * tale->beat_s, 0, 1);
    tale->dash_s = tale->beat_s - CROUCHES_S; /* below 0 she still stands: no trail */
    if (tale->dash_s <= 0) {
        return;
    }
    const float share = fminf(tale->dash_s / FLIES_S, 1), was = share - t->dt_s / FLIES_S;
    if (was <= 0) {
        tale_hold(tale, &PASSES, SWINGS_BY * FLIES_S);
    } else if (was < THROUGH_AT && share >= THROUGH_AT) {
        tale_hold(tale, &IS_THROUGH, (1 - THROUGH_AT) * FLIES_S);
    }
    hers->dashes = true;
    hers->flies = lerpf(FOLLOWS, 1, share);
    hers->dash_to = her_way(tale, share);
    hers->up_m = lerpf(-CROUCH_M, -LANDS_LOW_M, share) + RISES_M * sinf(PI_F * share);
    legs_in_flight(tale_her(t), hers, share);
    const Vec3 is = { hers->dash_to.x, hers->dash_to.y, tale_her(t)->hips.z };
    tale_sign(tale, SIGN_STREAK, tale_her(t)->hips, is, 0.4f);
    if (share >= 1) {
        tale->place = tale->dash_to;
        tale->dash_s = -1;
        tale_next(tale, BEAT_LANDED);
    }
}

/* aside at first, then straight past them */
static Vec2 her_way(const FightTale *tale, float share) {
    const float along = lands_softly(share), aside = clampf(along / PASSES_FROM, 0, 1);
    return tale_beside_her(tale, LANDS_AHEAD_M * along,
                           PASSES_LEFT_M * aside * aside * (3 - 2 * aside));
}

/* she gathers speed, keeps it past them, and loses it as she comes down */
static float lands_softly(float t) {
    const float all = 1 - 0.5f * (SPEEDS_UP + SLOWS_DOWN);
    if (t < SPEEDS_UP) {
        return 0.5f * t * t / SPEEDS_UP / all;
    }
    const float left = fmaxf(t - (1 - SLOWS_DOWN), 0);
    return (t - 0.5f * SPEEDS_UP - 0.5f * left * left / SLOWS_DOWN) / all;
}

/* from wherever they stood */
static void legs_in_flight(const Fighter *she, FighterWish *wish, float share) {
    const float stands_m = HIPS_STAND * she->make.build.hip_m;
    const Vec2 fwd = { cosf(she->face_rad), sinf(she->face_rad) };
    const float folds = clampf(share / FOLDS_BY, 0, 1),
                unfolds = clampf((share - UNFOLDS_BY) / (1 - UNFOLDS_BY), 0, 1);
    const float flies =
        folds * folds * (3 - 2 * folds) * (1 - unfolds * unfolds * (3 - 2 * unfolds));
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        const float ahead = side == SIDE_LEFT ? -1 : 1;
        const Vec3 stands = { ahead * STANDS_AHEAD_M, side_sign(side) * STANDS_BESIDE_M,
                              -(stands_m + wish->up_m) };
        const Vec3 off = vec3_sub(she->foot[side].to, she->hips);
        const Vec3 is = { off.x * fwd.x + off.y * fwd.y, off.y * fwd.x - off.x * fwd.y, off.z };
        wish->feet[side] = vec3_lerp(is, vec3_lerp(stands, FEET_FLY[side], flies), wish->flies);
    }
}
