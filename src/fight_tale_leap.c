/* The leap: she winds up deep in her knees, pushes off, and flies low and long past the three; her
 * blade swings once through each of them. All of it goes by the way she has come, so that the
 * blade is where the man is, whenever that may be. */
#include "fight_telling.h"

#define SLOWS_FROM_S 0.36f /* so long the men have to come to a halt */
#define SLOWS_IN_S 0.34f
#define SLOW_MOST 0.96f
#define EYES_PER_S 4.0f
#define CROUCHES_S 0.30f
#define FLIES_S 1.25f
#define LANDS_AHEAD_M 7.8f
#define PASSES_LEFT_M 0.55f
#define PASSES_FROM 0.28f /* of the way: from there on she goes straight past them */
#define SPEEDS_UP 0.14f   /* of the flight */
#define SLOWS_DOWN 0.32f
/* her hips, over where they are as she stands */
#define CROUCH_M 0.36f
#define DRAWS_BACK_M 0.14f
#define RISES_M 0.84f
#define LANDS_LOW_M 0.42f
/* her trunk, tangents */
#define LEANS_WOUND 0.65f
#define LEANS_FLYING 1.75f
#define LEANS_LANDED 0.35f
#define TWISTS_RAD 0.40f
/* her feet: parts of the way */
#define LEAVES_BY 0.14f /* from the ground to how they fly */
#define REAR_STAYS 0.03f
#define LANDS_FROM 0.78f
#define REAR_AFTER 0.04f
#define LEG_MOST 0.93f /* of its length */
/* her blade: a stroke for each man, forward, back, forward */
#define STROKE_RAD 1.05f /* to each side of straight out to her right */
#define HAND_RAD 0.75f
#define HAND_OUT_M 0.44f
#define HAND_AHEAD_M 0.10f
#define HAND_UNDER_NECK_M 0.34f
#define HAND_CLIMBS_M 0.14f
#define BLADE_SINKS 0.12f
#define BLADE_CLIMBS 0.55f /* low behind her, high before her */
#define FIRST_FROM_M 1.5f  /* so long before him that stroke begins */
#define LAST_TO_M 1.1f
/* dust */
#define PUSHES_HARD 1.2f
#define TEARS_HARD 0.25f
#define FOLLOWS 0.12f /* in a step, at first */

static const Vec2 WOUND_FEET[SIDE_COUNT] = { { -0.42f, 0.13f }, { 0.24f, -0.12f } };
static const Vec2 LANDED_FEET[SIDE_COUNT] = { { -0.56f, 0.16f }, { 0.30f, -0.12f } };
/* From her hips: the left one stretched behind her, the right knee up. Higher than 0.23 m under her
 * hips the left leg gets out over the hem, and her skirt stays folded up afterwards. */
static const Vec3 FLYING_FEET[SIDE_COUNT] = { { -0.74f, 0.10f, -0.34f },
                                              { 0.16f, -0.10f, -0.42f } };

static float smooth(float from, float to, float is) {
    const float t = clampf((is - from) / (to - from), 0, 1);
    return t * t * (3 - 2 * t);
}

/* she gathers speed, keeps it past them, and loses it as she comes down */
static float way_share(float t) {
    const float all = 1 - 0.5f * (SPEEDS_UP + SLOWS_DOWN);
    if (t < SPEEDS_UP) {
        return 0.5f * t * t / SPEEDS_UP / all;
    }
    const float left = fmaxf(t - (1 - SLOWS_DOWN), 0);
    return (t - 0.5f * SPEEDS_UP - 0.5f * left * left / SLOWS_DOWN) / all;
}

/* aside at first, then straight past them */
static Vec2 her_place(const FightTale *tale, float way) {
    return tale_beside_her(tale, LANDS_AHEAD_M * way, PASSES_LEFT_M * smooth(0, PASSES_FROM, way));
}

/* ---- the blade ---- */

/* how far ahead of where she began each of them is, the nearest first */
static void men_ahead(const Telling *t, float out_m[BANDIT_KINDS]) {
    for (int32_t kind = 0; kind < BANDIT_KINDS; kind++) {
        const Vec2 off = vec2_sub(tale_level(tale_man(t, kind)->hips), t->tale->place);
        float ahead_m = vec2_dot(off, t->tale->way);
        int32_t i = kind;
        for (; i > 0 && out_m[i - 1] > ahead_m; i--) {
            out_m[i] = out_m[i - 1];
        }
        out_m[i] = ahead_m;
    }
}

/* at once, and softly to its end */
static float swells(float t) {
    const float left = 1 - clampf(t, 0, 1);
    return 1 - left * left;
}

/* Of the swing: k * PI as she passes the k-th man, a quarter turn before the first she is wound up,
 * a quarter turn after the last it has gone through. */
static float swing_rad(const float ahead_m[BANDIT_KINDS], float is_m) {
    const float quarter = 0.5f * PI_F;
    if (is_m < ahead_m[0]) {
        return -quarter * swells((ahead_m[0] - is_m) / FIRST_FROM_M);
    }
    for (int32_t i = 1; i < BANDIT_KINDS; i++) {
        if (is_m < ahead_m[i]) {
            const float apart_m = fmaxf(ahead_m[i] - ahead_m[i - 1], 1e-3f);
            return PI_F * ((float)(i - 1) + (is_m - ahead_m[i - 1]) / apart_m);
        }
    }
    const float past_m = is_m - ahead_m[BANDIT_KINDS - 1];
    return PI_F * (BANDIT_KINDS - 1) + quarter * swells(past_m / LAST_TO_M);
}

/* The hand goes round her shoulder, the blade farther than the hand; the edge turns over between
 * two strokes. */
static MovePose swings(float rad, float leans) {
    const float forward = sinf(rad), quarter = 0.5f * PI_F;
    const float blade = quarter - STROKE_RAD * forward, hand = quarter - HAND_RAD * forward;
    const Vec3 fwd = { cosf(blade), -sinf(blade), BLADE_CLIMBS * forward - BLADE_SINKS };
    const Vec3 goes = { sinf(blade), cosf(blade), 0 };
    return (MovePose){ .guard = { HAND_AHEAD_M + HAND_OUT_M * cosf(hand),
                                  -HAND_OUT_M * sinf(hand) - 0.06f,
                                  HAND_CLIMBS_M * forward - HAND_UNDER_NECK_M },
                       .fwd = vec3_norm(fwd),
                       .edge = vec3_add(vec3_scale(goes, cosf(rad)), (Vec3){ 0, 0, forward }),
                       .chest_rad = TWISTS_RAD * forward,
                       .ahead = leans };
}

static void holds_now(FightTale *tale, const MovePose *pose) {
    tale->held = tale->holds = *pose;
    tale->hold_long_s = 0;
}

/* ---- the legs ---- */

static Vec3 on_ground(const Telling *t, Vec2 at) {
    return (Vec3){ at.x, at.y, terrain_height(t->terrain, at.x, at.y) };
}

/* one stays behind for the push, both come down one after the other */
static Vec3 foot_at(const Telling *t, int32_t side, float way, Vec3 hips) {
    const FightTale *tale = t->tale;
    const float later = side == SIDE_LEFT ? REAR_STAYS : 0,
                last = side == SIDE_LEFT ? REAR_AFTER : 0;
    const Vec2 left = { -tale->way.y, tale->way.x };
    const Vec3 fly = FLYING_FEET[side];
    const Vec2 flat = vec2_add(vec2_scale(tale->way, fly.x), vec2_scale(left, fly.y));
    const Vec3 flies = { hips.x + flat.x, hips.y + flat.y, hips.z + fly.z };
    const Vec3 from = on_ground(t, tale_beside_her(tale, WOUND_FEET[side].x, WOUND_FEET[side].y));
    const Vec3 to = on_ground(t, tale_beside_her(tale, LANDS_AHEAD_M + LANDED_FEET[side].x,
                                                 PASSES_LEFT_M + LANDED_FEET[side].y));
    const Vec3 up = vec3_lerp(from, flies, smooth(later, later + LEAVES_BY, way));
    const Vec3 at = vec3_lerp(up, to, smooth(LANDS_FROM + last, 1, way)), leg = vec3_sub(at, hips);
    const BodyBuild *build = &tale_her(t)->make.build;
    const float most_m = LEG_MOST * (build->thigh_m + build->shank_m);
    return vec3_add(hips, vec3_scale(leg, fminf(1, most_m / fmaxf(vec3_len(leg), 1e-3f))));
}

/* ---- both ---- */

static void crouches(const Telling *t, const float ahead_m[]) {
    FightTale *tale = t->tale;
    FighterWish *hers = tale_wish(t, TALE_SHE);
    const float down = smooth(0, CROUCHES_S, tale->beat_s);
    if (tale->beat_s <= t->dt_s) {
        const MovePose wound = swings(swing_rad(ahead_m, 0), LEANS_WOUND);
        tale_hold(tale, &wound, CROUCHES_S);
    }
    hers->dash_to = tale_beside_her(tale, -DRAWS_BACK_M * down, 0);
    hers->up_m = -CROUCH_M * down;
}

static void flies(const Telling *t, const float ahead_m[], float way) {
    FightTale *tale = t->tale;
    FighterWish *hers = tale_wish(t, TALE_SHE);
    const float leans = lerpf(LEANS_WOUND, LEANS_FLYING, smooth(0, 0.2f, way)) -
                        (LEANS_FLYING - LEANS_LANDED) * smooth(0.65f, 1, way);
    const MovePose pose = swings(swing_rad(ahead_m, LANDS_AHEAD_M * way), leans);
    holds_now(tale, &pose);
    hers->dash_to =
        vec2_add(her_place(tale, way),
                 vec2_scale(tale->way, -DRAWS_BACK_M * (1 - smooth(0, PASSES_FROM, way))));
    hers->up_m = -lerpf(CROUCH_M, LANDS_LOW_M, way) + RISES_M * 4 * way * (1 - way);
}

void tale_leap(const Telling *t) {
    FightTale *tale = t->tale;
    FighterWish *hers = tale_wish(t, TALE_SHE);
    tale_they_stand(t);
    tale_she_faces_them(t);
    tale->slow = SLOW_MOST * clampf((tale->beat_s - SLOWS_FROM_S) / SLOWS_IN_S, 0, 1);
    tale->eyes = clampf(EYES_PER_S * tale->beat_s, 0, 1);
    tale->dash_s = tale->beat_s - CROUCHES_S; /* below 0 she still stands: no trail */
    const float way = way_share(clampf(tale->dash_s / FLIES_S, 0, 1));
    float ahead_m[BANDIT_KINDS] = { 0 };
    men_ahead(t, ahead_m);
    if (tale->dash_s <= 0) {
        crouches(t, ahead_m);
    } else {
        flies(t, ahead_m, way);
    }
    hers->dashes = true;
    hers->flies = lerpf(FOLLOWS, 1, clampf(tale->beat_s / CROUCHES_S, 0, 1));
    const float stands_m = fight_hips_stand_m(tale_her(t));
    const Vec3 under = on_ground(t, hers->dash_to);
    const Vec3 hips = { under.x, under.y, under.z + stands_m + hers->up_m };
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        hers->feet[side] =
            vec3_lerp(tale_her(t)->foot[side].to, foot_at(t, side, way, hips), hers->flies);
    }
    const bool pushes = tale->dash_s > 0 && tale->dash_s <= t->dt_s,
               lands = tale->dash_s >= FLIES_S;
    if (tale->dash_s > 0) {
        tale_sign(tale, SIGN_STREAK, tale_her(t)->hips, hips,
                  pushes || lands ? PUSHES_HARD : TEARS_HARD);
    }
    if (lands) {
        tale->place = tale->dash_to;
        tale->dash_s = -1;
        tale_next(tale, BEAT_LANDED);
    }
}

void tale_leaps(FightTale *tale) {
    tale->dash_from = tale->place;
    tale->dash_to = tale_beside_her(tale, LANDS_AHEAD_M, PASSES_LEFT_M);
    tale->dash_from_rad = tale->dash_to_rad = atan2f(tale->way.y, tale->way.x);
    tale_next(tale, BEAT_LEAP);
}
