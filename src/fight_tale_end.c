/* The end: they get up and come once more, all together. Time slows, she leaps, and one cut goes
 * past all three (fight_tale_leap.c); then she stands with her back to them, wipes her sword and
 * puts it away, and at the click of her guard they fall (fight_tale_sheathe.c). */
#include "fight_telling.h"

/* they rise */
#define RISES_IN_S 1.2f
#define RESTS_MPS 0.3f
#define LIES_UNDER_M 0.35f
#define WALKS_MPS 3.6f
#define READY_M 0.5f
#define READY_MOST_S 14.0f /* nobody waits for ever for a man who cannot come */
#define BREATHES_S 0.30f
/* they run, each in his own lane: on her right side as she passes, one after the other */
#define RUNS_MPS 3.5f
#define RUNS_FROM_M 2.4f /* farther off than where the time stands still */
#define RUNS_TO_M (-3.0f)
#define STOPS_PER_S 3.0f
#define RAISES_AFTER_S 0.10f
#define LEAPS_AT_M 3.1f /* when the first of them is so near */
#define RUSH_MOST_S 3.0f

typedef struct { /* where he is when the time stands still, from her place */
    float ahead_m, left_m, rises_after_s;
} Lane;
static const Lane LANE[BANDIT_KINDS] = {
    [BANDIT_THROWER] = { 3.1f, -0.28f, 0.45f },
    [BANDIT_HEAVY] = { 4.4f, -0.70f, 0.35f },
    [BANDIT_QUICK] = { 5.6f, -0.35f, 0.0f },
};

/* ahead of her, to her left, when she has landed: there they come to a halt and will fall, and
 * nobody hides another */
static const Vec2 STOPS[BANDIT_KINDS] = {
    [BANDIT_THROWER] = { -5.7f, -1.02f },
    [BANDIT_HEAVY] = { -4.7f, -1.11f },
    [BANDIT_QUICK] = { -3.7f, -1.16f },
};

static bool gets_ready(const Telling *t, BanditKind kind);
static void gets_up(const Telling *t, BanditKind kind);
static void he_runs(const Telling *t, BanditKind kind);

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
    if (f->sword.where != SWORD_IN_HANDS) {
        (void)tale_fetches_sword(t, kind);
        return false;
    }
    const float far_m = tale_goes_to(t, kind, in_lane(t->tale, kind, RUNS_FROM_M), WALKS_MPS);
    return far_m < READY_M && f->phase == PHASE_GUARD;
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
        tale_leaps(tale);
    }
}

/* His sword is raised for the blow that never comes down. */
static void he_runs(const Telling *t, BanditKind kind) {
    FightTale *tale = t->tale;
    const Fighter *f = tale_man(t, kind);
    FighterWish *wish = tale_wish(t, kind);
    const bool runs = tale->beat <= BEAT_LEAP;
    const Vec2 to = runs ? in_lane(tale, kind, RUNS_TO_M - LANE[kind].ahead_m)
                         : tale_beside_her(tale, STOPS[kind].x, STOPS[kind].y);
    const Vec2 off = vec2_sub(to, tale_level(f->hips));
    const float mps = runs ? RUNS_MPS : fminf(RUNS_MPS, STOPS_PER_S * vec2_len(off));
    wish->at = -1;
    wish->face_rad = runs ? atan2f(off.y, off.x) : f->face_rad;
    wish->go_mps = vec2_scale(vec2_norm(off), mps);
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
