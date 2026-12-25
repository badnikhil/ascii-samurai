#include "fight_telling.h"

#define LOOKS_AHEAD_M 0.40f
#define TURNS_AWAY_M 1.0f
#define SLOWS_PER_S 1.7f
#define SLOWEST_MPS 0.7f
#define IS_THERE_M 0.12f
#define HURRIES_FROM_MPS 1
#define CALM_HURRY 0.2f
#define ASLANT_RAD 0.65f
#define BLOW_ROUNDS_S 0.001f
/* to the sword that sticks in the ground */
#define FETCHES_MPS 2.6f
#define FETCHES_FROM_M 0.40f /* so far from the hilt he stands */
#define TRIES_FROM_M 0.35f   /* of that place; fight_take knows whether he reaches it */

const MovePose TALE_AT_REST = {
    { 0.12f, -0.26f, -0.50f }, { 0.45f, -0.12f, -0.88f }, { 0.88f, 0, 0.45f }, 0, 0, 0, 0
};

void tale_next(FightTale *tale, TaleBeat beat) {
    tale->beat = beat;
    tale->beat_s = 0;
}

void tale_sign(FightTale *tale, TaleSignKind kind, Vec3 at, Vec3 to, float hard) {
    tale->sign = (TaleSign){ kind, at, to, hard };
}

void tale_hold(FightTale *tale, const MovePose *pose, float in_s) {
    tale->held = move_between(&tale->held, &tale->holds,
                              clampf(tale->hold_s / fmaxf(tale->hold_long_s, 1e-4f), 0, 1));
    tale->holds = *pose;
    tale->hold_s = 0;
    tale->hold_long_s = in_s;
}

void tale_she_faces_them(const Telling *t) {
    tale_wish(t, TALE_SHE)->face_rad = atan2f(t->tale->way.y, t->tale->way.x);
}

Vec2 tale_beside_her(const FightTale *tale, float ahead_m, float left_m) {
    const Vec2 left = { -tale->way.y, tale->way.x };
    return vec2_add(tale->place,
                    vec2_add(vec2_scale(tale->way, ahead_m), vec2_scale(left, left_m)));
}

Vec2 tale_quick_from(const FightTale *tale, float far_m) {
    return tale_beside_her(tale, -far_m * cosf(ASLANT_RAD), -far_m * sinf(ASLANT_RAD));
}

float tale_goes_to(const Telling *t, BanditKind kind, Vec2 to, float mps) {
    FighterWish *wish = tale_wish(t, kind);
    const Vec2 off = vec2_sub(to, tale_level(tale_man(t, kind)->hips));
    const float far_m = vec2_len(off);
    /* who has far to go looks where he goes; once he faces her, a little way does not turn him */
    const bool faces = tale_man(t, kind)->wish.at >= 0;
    if (far_m > (faces ? TURNS_AWAY_M : LOOKS_AHEAD_M)) {
        wish->at = -1;
        wish->face_rad = atan2f(off.y, off.x);
    }
    wish->go_mps = far_m < IS_THERE_M
                       ? (Vec2){ 0, 0 }
                       : vec2_scale(off, clampf(SLOWS_PER_S * far_m, SLOWEST_MPS, mps) / far_m);
    wish->hurry = mps > HURRIES_FROM_MPS ? 1 : CALM_HURRY;
    return far_m;
}

float tale_blow_s(const Fighter *f, FighterMove move) {
    return (move_phase_s(move, PHASE_WIND_UP) + move_phase_s(move, PHASE_CUT)) / f->make.quick;
}

float tale_lands_in_s(const Telling *t, BanditKind kind, FighterMove move, float mps, Vec2 to) {
    const Fighter *f = tale_man(t, kind);
    if (f->phase == PHASE_WIND_UP) {
        return (f->phase_long_s - f->phase_s + move_phase_s(move, PHASE_CUT)) / f->make.quick;
    }
    const float far_m = vec2_len(vec2_sub(to, tale_level(f->hips)));
    const float blow_s = tale_blow_s(f, move);
    return blow_s + fmaxf(far_m - fighter_reach_m(f) - blow_s * mps, 0) / mps;
}

void tale_runs_in(const Telling *t, BanditKind kind, FighterMove move, float mps, Vec2 to) {
    const Fighter *f = tale_man(t, kind);
    FighterWish *wish = tale_wish(t, kind);
    wish->at = t->tale->of[TALE_SHE]; /* he sees nothing but her */
    wish->go_mps = vec2_scale(vec2_norm(vec2_sub(to, tale_level(f->hips))), mps);
    wish->hurry = 1;
    if (f->phase == PHASE_GUARD &&
        tale_lands_in_s(t, kind, move, mps, to) <= tale_blow_s(f, move) + BLOW_ROUNDS_S) {
        wish->move = move;
    }
}

bool tale_fetches_sword(const Telling *t, BanditKind kind) {
    const Fighter *f = tale_man(t, kind);
    if (f->sword.where == SWORD_IN_HANDS) {
        return f->phase != PHASE_GUARD;
    }
    const Vec2 hilt = tale_level(f->sword.pose.guard), off = vec2_sub(hilt, tale_level(f->hips));
    const Vec2 beside_it = vec2_sub(hilt, vec2_scale(vec2_norm(off), FETCHES_FROM_M));
    const float far_m = tale_goes_to(t, kind, beside_it, FETCHES_MPS);
    FighterWish *wish = tale_wish(t, kind);
    wish->at = -1;
    wish->face_rad = atan2f(off.y, off.x);
    if (far_m < TRIES_FROM_M) {
        (void)fight_take(t->fight, t->tale->of[kind]);
    }
    return true;
}
