#include "whet_pose.h"

#include <math.h>
#include <string.h>

#include "clock.h"
#include "glide.h"
#include "hero_sword_axes.h"
#include "hero_sword_place.h"
#include "rotation.h"

/* Kneeling, as hero_sit.c has it: her knees stay where they are and her hips go round them. */
#define HIPS_UP_M 0.245f
#define KNEE_UP_M 0.062f
#define KNEE_ASIDE_M 0.115f
#define ANKLE_ASIDE_M 0.055f
#define ANKLE_UP_M 0.052f
#define BALL_BACK_M 0.137f
#define BALL_UP_M 0.030f
#define TOE_BACK_M 0.050f
#define SHOULDER_UP_M (SHOULDER_HEIGHT_M - HIP_HEIGHT_M - WAIST_TO_PELVIS_M - WAIST_TO_NECK_M)
#define PALM_M (0.5f * HAND_M)
#define ARM_M (0.995f * (UPPER_ARM_M + FOREARM_M))

/* The blade lies aslant over the stone and goes over it from near its point to near the guard. */
#define YAW_RAD 0.60f
#define YAWS_RAD 0.10f
#define HILT_HIGHER 0.075f /* a tangent: her fist has room over the stand */
#define FROM_M 0.55f
#define TO_M 0.13f
#define STONE_WAY_M 0.062f /* and along the stone, each way from its middle */
#define FINGERS_ON_M 0.050f /* those of her left hand press it down, so far beyond the stone */
#define LEADS_S 0.13f /* hips and shoulders are so far ahead of the hands */

#define GATHERS_S 0.55f /* from the end of one thing into the next */
#define BREATHS_HZ 0.20f

/* the stand comes out of her robe and goes back there */
static const Vec3 BEFORE_HER_M = { 0.25f, 0, 0.10f }; /* from her hips */
static const Vec3 IN_ROBE_M = { 0.20f, -0.02f, 0.555f };
static const Vec3 LADLE_LIES_M = { 0.33f, 0.40f, 0.030f }, CUP_LIES_M = { 0.70f, 0.44f, 0.030f };

typedef struct {
    float at_s;
    Vec3 at;
} WayKey;

typedef struct { /* what the bones are worked out from, in the world */
    Vec3 pelvis;
    BodyAxes hips, chest, head;
    Vec3 palm[SIDE_COUNT], fingers[SIDE_COUNT];
    Vec3 ankle[SIDE_COUNT], ball[SIDE_COUNT], toe[SIDE_COUNT];
} Frame;

static float eased(float from_s, float to_s, float s);
static Vec3 along_keys(const WayKey *keys, int32_t count, float s);
static Vec3 way_of(const Whetstone *whet, Vec3 way);
static BodyAxes axes_of(const Whetstone *whet, const BodyAxes *axes);
static float drawn_s(const Whetstone *whet);
static KatanaPose on_stone(const Whetstone *whet, float along, float turn, float lift_m);
static KatanaPose held_up(const Whetstone *whet);
static KatanaPose pose_between(const KatanaPose *a, const KatanaPose *b, float share);
static void trunk_for(const Whetstone *whet, WhetPosture *out);
static void hands_rest(WhetPosture *out);
static void hands_on_blade(WhetPosture *out, float on_m, bool from_below);
static void hands_set_stone(float s, WhetPosture *out, WhetThings *things);
static void hands_wet(const Whetstone *whet, WhetPosture *out, WhetThings *things);
static WhetPosture posture_for(const Whetstone *whet, WhetThings *things);
static Frame frame_of(const Whetstone *whet, const WhetPosture *posture);
static Frame frame_standing(const Skeleton *stood);
static Frame frame_between(const Frame *a, const Frame *b, float share);
static void pose_trunk(const Frame *frame, Skeleton *body);
static void pose_legs(const Frame *frame, Skeleton *body);
static float pose_arm(const Frame *frame, int32_t side, float grip, Skeleton *body);
static void set_channel(HeroSword *sword, int32_t channel, float to, float dt_s);
static void hold_blade(WhetPose *pose, const Whetstone *whet, const WhetHer *her, float share,
                       float dt_s);

void whet_pose_begin(WhetPose *pose, const Whetstone *whet, const Skeleton *stood) {
    *pose = (WhetPose){ .stood = *stood, .doing = whet->doing };
    trunk_for(whet, &pose->now);
    hands_rest(&pose->now);
    pose->from = pose->now;
}

float whet_pose_contact_m(const Whetstone *whet) {
    return lerpf(FROM_M, TO_M, 0.5f * (whet->along + 1));
}

void whet_pose_step(WhetPose *pose, const Whetstone *whet, const WhetHer *her,
                    const SwordSurroundings *around, float dt_s) {
    if (pose->doing != whet->doing) {
        pose->from = pose->now;
        pose->had_blade = whet->has_blade && pose->doing != WHET_RESTS;
        pose->doing = whet->doing;
    }
    pose->things_prev = pose->things;
    const float share = eased(0, GATHERS_S, whet->doing_s);
    const WhetPosture to = posture_for(whet, &pose->things), *from = &pose->from;
    WhetPosture *now = &pose->now;
    now->lean = lerpf(from->lean, to.lean, share);
    now->twist = lerpf(from->twist, to.twist, share);
    now->bow = lerpf(from->bow, to.bow, share);
    now->rock_m = lerpf(from->rock_m, to.rock_m, share);
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        now->palm[side] = vec3_lerp(from->palm[side], to.palm[side], share);
        now->fingers[side] = vec3_norm(vec3_lerp(from->fingers[side], to.fingers[side], share));
        now->inward[side] = vec3_norm(vec3_lerp(from->inward[side], to.inward[side], share));
    }
    now->blade = to.blade;

    Frame frame = frame_of(whet, now);
    const float t = whet->doing_s, whole_s = whetstone_lasts_s(whet->doing);
    const bool rises = whet->doing == WHET_RISES;
    float stands = 0, hands = 0; /* 1: as when she stands */
    if (rises || whet->doing == WHET_KNEELS) {
        const float s = rises ? whole_s - t : t;
        stands = 1 - eased(0.15f, 0.80f * whole_s, s);
        hands = 1 - eased(0, 0.30f * whole_s, s);
        const Frame stood = frame_standing(&pose->stood);
        const Frame knelt = frame;
        frame = frame_between(&knelt, &stood, stands);
        /* over her feet she bows as she goes down */
        const Vec3 before = vec3_add(frame.pelvis, way_of(whet, BEFORE_HER_M));
        const float down = eased(0.52f * whole_s, 0.86f * whole_s, s);
        const Vec3 stand = vec3_lerp(before, whetstone_place(whet, WHET_STAND_AT_M), down);
        for (int32_t side = 0; side < SIDE_COUNT; side++) {
            const Vec3 by = { -0.02f, side_sign(side) * 0.075f, WHET_STAND_HALF_M.z };
            const Vec3 holds = vec3_add(stand, way_of(whet, by));
            const float lets_go = eased(0.88f * whole_s, whole_s, s);
            frame.palm[side] = vec3_lerp(vec3_lerp(holds, knelt.palm[side], lets_go),
                                         stood.palm[side], hands);
        }
        const Vec3 off = vec3_sub(stand, whet->at);
        const Vec2 flat = vec2_rot((Vec2){ off.x, off.y }, -whet->heading_rad);
        pose->things.stand = (Vec3){ flat.x, flat.y, off.z };
        pose->things.has_stand = hands < 0.5f;
    }
    skeleton_begin_step(her->body);
    pose_trunk(&frame, her->body);
    pose_legs(&frame, her->body);
    float grip = 0;
    if (whet->has_blade) {
        hold_blade(pose, whet, her, share, dt_s);
        grip = her->sword->channel[SWORD_RIGHT];
        const KatanaPose hilt = { her->sword->sweep.base, her->sword->axes };
        const Vec3 fist = vec3_sub(hilt.guard, vec3_scale(hilt.axes.fwd, RIGHT_GRIP_M));
        const Vec3 mouth = vec3_add(her->sword->sheath.mouth,
                                    vec3_scale(her->sword->sheath.to_tip, 0.03f));
        frame.palm[SIDE_RIGHT] = vec3_lerp(frame.palm[SIDE_RIGHT], fist, grip);
        frame.palm[SIDE_LEFT] = vec3_lerp(frame.palm[SIDE_LEFT], mouth,
                                          her->sword->channel[SWORD_LEFT_MOUTH]);
    }
    pose->short_m = fmaxf(pose_arm(&frame, SIDE_LEFT, 0, her->body),
                          pose_arm(&frame, SIDE_RIGHT, grip, her->body));
    HeroSit *sit = her->sit;
    sit->hands_left = 1 - hands;
    memcpy(sit->hand_prev, sit->hand, sizeof sit->hand);
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        const Vec3 fingers = frame.fingers[side], in = way_of(whet, now->inward[side]);
        sit->hand[side] = (SitHand){
            .axes = body_axes_from(vec3_cross(in, fingers), in),
            .grips = side == SIDE_RIGHT ? grip : her->sword->channel[SWORD_LEFT_MOUTH],
        };
    }
    if (!whet->has_blade) {
        if (her->sword->channel[SWORD_RIGHT] > 0) { /* it has just gone home */
            hero_sword_put_on(her->sword, her->body);
        }
        hero_sword_hold(her->sword, her->body, around, dt_s);
    }
}

/* The sword in the world, and how far her hands are on it. Up to the moment its point leaves the
 * sheath it stays in the line of that. */
static void hold_blade(WhetPose *pose, const Whetstone *whet, const WhetHer *her, float share,
                       float dt_s) {
    HeroSword *sword = her->sword;
    const float s = drawn_s(whet);
    set_channel(sword, SWORD_RIGHT, eased(0.35f, 0.75f, s), dt_s);
    set_channel(sword, SWORD_LEFT_MOUTH, eased(0.35f, 0.75f, s) * (1 - eased(1.75f, 2.1f, s)),
                dt_s);
    set_channel(sword, SWORD_SHEATH_TURN, eased(0.3f, 1.2f, s) * (1 - eased(1.9f, 2.7f, s)), dt_s);
    set_channel(sword, SWORD_OUT, (BLADE_M + 0.02f) * eased(0.75f, 1.8f, s), dt_s);
    const SwordHold in_line = hero_sword_wanted_hold(sword, her->body);
    const KatanaPose slides = {
        vec3_add(hero_shoulders_middle(her->body),
                 body_axes_vector(&her->body->chest, in_line.base)),
        axes_from_within(&her->body->chest, &in_line.axes),
    };
    const KatanaPose *to = &pose->now.blade;
    KatanaPose there = *to;
    if (pose->had_blade && s >= whetstone_lasts_s(WHET_DRAWS)) {
        there = pose_between(&pose->from.blade, to, share);
    }
    pose->now.blade = there;
    there = (KatanaPose){ whetstone_place(whet, there.guard), axes_of(whet, &there.axes) };
    const KatanaPose now = pose_between(&slides, &there, eased(1.75f, 2.8f, s));
    hero_sword_follow(sword, her->body, now.guard, &now.axes, false);
}

/* so far she is with drawing it, seconds of WHET_DRAWS; put away it goes the same way back */
static float drawn_s(const Whetstone *whet) {
    const float whole_s = whetstone_lasts_s(WHET_DRAWS);
    return whet->doing == WHET_DRAWS      ? whet->doing_s
           : whet->doing == WHET_SHEATHES ? whole_s - whet->doing_s
                                          : whole_s;
}

/* turn: 0 one side on the stone .. 1 the other. The place where the edge touches is on the stone,
 * and the sword goes from there. */
static KatanaPose on_stone(const Whetstone *whet, float along, float turn, float lift_m) {
    const float yaw = YAW_RAD - YAWS_RAD * along, on_m = lerpf(FROM_M, TO_M, 0.5f * (along + 1));
    const Vec3 fwd = vec3_norm((Vec3){ cosf(yaw), sinf(yaw), -HILT_HIGHER });
    const Vec3 aside = vec3_norm(vec3_cross(fwd, (Vec3){ 0, 0, 1 })); /* away from her */
    const Vec3 up = vec3_cross(aside, fwd);
    const float angle = lerpf(-whet->tilt_rad, PI_F + whet->tilt_rad, turn);
    const Vec3 edge = vec3_add(vec3_scale(aside, cosf(angle)), vec3_scale(up, sinf(angle)));
    const Vec3 on = { WHET_STAND_AT_M.x + STONE_WAY_M * along, WHET_STAND_AT_M.y,
                      WHET_STONE_TOP_M + lift_m };
    const float half_m = 0.5f * lerpf(0.031f, 0.021f, on_m / BLADE_M);
    const Vec3 to_edge = vec3_scale(edge, katana_curve_m(on_m) + half_m);
    return (KatanaPose){ vec3_sub(vec3_sub(on, vec3_scale(fwd, on_m)), to_edge),
                         axes_along(fwd, edge) };
}

/* Before her, the hilt high at her right and the point low at her left: the flat of it looks up and
 * to her left, and turns in her hands. */
static KatanaPose held_up(const Whetstone *whet) {
    const Vec3 way = vec3_norm((Vec3){ 0.28f, 0.80f, -0.46f });
    const Vec3 fwd = rotation_apply((Vec3){ 0, whet->pitch_rad, 0 }, way);
    const Vec3 level = vec3_norm(vec3_cross((Vec3){ 0, 0, 1 }, fwd));
    const Vec3 up = vec3_cross(fwd, level);
    const float roll = whet->roll_rad + (whet->side ? PI_F : 0);
    const Vec3 flat = vec3_add(vec3_scale(up, cosf(roll)), vec3_scale(level, sinf(roll)));
    return (KatanaPose){ { 0.285f, -0.175f, 0.640f }, body_axes_from(flat, vec3_cross(fwd, flat)) };
}

static KatanaPose pose_between(const KatanaPose *a, const KatanaPose *b, float share) {
    const Vec3 turn = vec3_scale(rotation_between(&a->axes, &b->axes), share);
    return (KatanaPose){ vec3_lerp(a->guard, b->guard, share), axes_turned(&a->axes, turn) };
}

static WhetPosture posture_for(const Whetstone *whet, WhetThings *things) {
    WhetPosture to = { 0 };
    trunk_for(whet, &to);
    hands_rest(&to);
    things->has_stand = 1;
    things->has_stone = whet->has_stone;
    things->stand = WHET_STAND_AT_M;
    things->stone = WHET_STAND_AT_M;
    things->stone.z = WHET_STONE_TOP_M - 2 * WHET_STONE_HALF_M.z;
    things->ladle = LADLE_LIES_M;
    things->cup = CUP_LIES_M;
    to.blade = on_stone(whet, whet->along, (float)whet->side, 0);
    const float on_m = whet_pose_contact_m(whet);
    switch (whet->doing) {
    case WHET_SETS: hands_set_stone(whet->doing_s / whetstone_lasts_s(WHET_SETS), &to, things); break;
    case WHET_PACKS:
        hands_set_stone(1 - whet->doing_s / whetstone_lasts_s(WHET_PACKS), &to, things);
        break;
    case WHET_WETS:
        if (whet->has_blade) {
            to.blade = on_stone(whet, -0.9f, (float)whet->side, 0.07f);
        }
        hands_wet(whet, &to, things);
        break;
    case WHET_DRAWS:
    case WHET_SHEATHES:
    case WHET_GRINDS: hands_on_blade(&to, on_m, false); break;
    case WHET_TURNS: {
        const float s = whet->doing_s / whetstone_lasts_s(WHET_TURNS);
        const float lift_m = 0.11f * eased(0, 0.4f, s) * (1 - eased(0.6f, 1, s));
        to.blade = on_stone(whet, whet->along, fabsf((float)whet->side - eased(0.15f, 0.85f, s)),
                            lift_m);
        hands_on_blade(&to, on_m, false);
        to.palm[SIDE_LEFT] = vec3_add(to.palm[SIDE_LEFT], (Vec3){ -0.02f, 0.5f * lift_m, lift_m });
        break;
    }
    case WHET_LOOKS:
        to.blade = held_up(whet);
        hands_on_blade(&to, 0.50f, true);
        break;
    default: break;
    }
    return to;
}

/* She pushes with her hips and her right shoulder and draws back with them; they are ahead of her
 * hands, and set off for the way back while those still come to rest. */
static void trunk_for(const Whetstone *whet, WhetPosture *out) {
    const float breath = sinf(TAU_F * BREATHS_HZ * whet->doing_s);
    const float ahead = clampf(whet->along + LEADS_S * whet->along_per_s, -1.1f, 1.1f);
    const float s = whet->doing_s, bows = eased(0.5f, 1.2f, s) * (1 - eased(2.7f, 3.4f, s));
    switch (whet->doing) {
    case WHET_KNEELS:
        *out = (WhetPosture){ .lean = 0.06f + 0.55f * eased(0.7f, 1.4f, s), .bow = 0.35f };
        break;
    case WHET_RISES: *out = (WhetPosture){ .lean = 0.40f, .bow = 0.25f }; break;
    case WHET_SETS:
    case WHET_PACKS: *out = (WhetPosture){ .lean = 0.42f, .twist = 0.10f, .bow = 0.35f }; break;
    case WHET_WETS:
        *out = (WhetPosture){ .lean = 0.40f + 0.28f * bows,
                              .twist = -0.22f * bows,
                              .bow = 0.30f,
                              .rock_m = 0.03f * bows };
        break;
    case WHET_DRAWS:
    case WHET_SHEATHES:
    case WHET_TURNS:
    case WHET_GRINDS:
        *out = (WhetPosture){ .lean = 0.47f + 0.15f * ahead,
                              .twist = 0.06f + 0.25f * ahead,
                              .bow = 0.36f - 0.10f * ahead,
                              .rock_m = 0.026f + 0.022f * ahead };
        break;
    case WHET_LOOKS:
        *out = (WhetPosture){ .lean = 0.05f, .twist = -0.10f, .bow = 0.42f + 0.02f * breath };
        break;
    default: *out = (WhetPosture){ .lean = 0.06f - 0.012f * breath, .bow = 0.20f }; break;
    }
}

static void hands_rest(WhetPosture *out) {
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        const float to_left = side_sign(side);
        out->palm[side] = (Vec3){ 0.275f, to_left * 0.105f, 0.238f };
        out->fingers[side] = vec3_norm((Vec3){ 0.88f, -0.30f * to_left, -0.42f });
        out->inward[side] = vec3_norm((Vec3){ -0.42f, -0.10f * to_left, -0.90f });
    }
}

/* Her right hand has the hilt (whet_pose_step); the fingers of her left lie on the flat, or carry
 * it from below. */
static void hands_on_blade(WhetPosture *out, float on_m, bool from_below) {
    const KatanaPose *blade = &out->blade;
    const float at_m = fminf(on_m + (from_below ? 0 : FINGERS_ON_M), 0.62f);
    const Vec3 there = vec3_add(blade->guard, vec3_scale(blade->axes.fwd, at_m));
    const float up = from_below ? -1.0f : 1.0f;
    out->fingers[SIDE_LEFT] = vec3_norm((Vec3){ 0.70f, -0.60f, -0.28f * up });
    out->inward[SIDE_LEFT] = vec3_norm((Vec3){ -0.25f, 0.10f, -0.95f * up });
    out->palm[SIDE_LEFT] =
        vec3_add(vec3_sub(there, vec3_scale(out->fingers[SIDE_LEFT], 0.045f)),
                 (Vec3){ 0, 0, 0.020f * up });
    out->palm[SIDE_RIGHT] = vec3_sub(blade->guard, vec3_scale(blade->axes.fwd, RIGHT_GRIP_M));
}

/* s: 0 .. 1; out of the fold of her robe onto the stand, her left hand beside it */
static void hands_set_stone(float s, WhetPosture *out, WhetThings *things) {
    const Vec3 rest = out->palm[SIDE_RIGHT], put = { WHET_STAND_AT_M.x - 0.02f, 0.02f, 0.245f };
    const Vec3 above = { put.x, put.y, put.z + 0.06f };
    const WayKey right[] = { { 0, rest }, { 0.30f, IN_ROBE_M }, { 0.62f, above }, { 0.74f, put },
                          { 1, rest } };
    const Vec3 left_rest = out->palm[SIDE_LEFT], beside = { 0.55f, 0.125f, 0.235f };
    const WayKey left[] = { { 0.40f, left_rest }, { 0.66f, beside }, { 0.80f, beside }, { 1, left_rest } };
    out->palm[SIDE_RIGHT] = along_keys(right, 5, s);
    out->palm[SIDE_LEFT] = along_keys(left, 4, s);
    out->fingers[SIDE_RIGHT] = vec3_norm((Vec3){ 0.72f, 0.45f, -0.25f });
    out->inward[SIDE_RIGHT] = (Vec3){ 0, 0, -1 };
    things->has_stone = s > 0.30f;
    if (s < 0.74f) {
        things->stone = vec3_sub(out->palm[SIDE_RIGHT], vec3_sub(put, things->stone));
    }
}

/* She takes the ladle, dips it into the water, tips it over the stone and lays it down again. */
static void hands_wet(const Whetstone *whet, WhetPosture *out, WhetThings *things) {
    const float s = whet->doing_s, water_m = whet->water_m;
    const Vec3 over = { 0.60f, 0.36f, 0.36f }, over_cup = { 0.90f, 0.30f, 0.13f };
    const Vec3 dips = { 0.63f, 0.34f, water_m + 0.29f }, dips_cup = { 0.87f, 0.28f, water_m - 0.02f };
    const Vec3 pours = { 0.40f, 0.36f, 0.41f }, pours_cup = { 0.565f, 0.035f, 0.36f };
    const WayKey hand[] = { { 0.55f, LADLE_LIES_M }, { 1.05f, over }, { 1.30f, dips }, { 1.45f, dips },
                         { 2.0f, pours }, { 2.75f, pours }, { 3.25f, LADLE_LIES_M } };
    const WayKey cup[] = { { 0.55f, CUP_LIES_M }, { 1.05f, over_cup }, { 1.30f, dips_cup },
                        { 1.45f, dips_cup }, { 2.0f, pours_cup }, { 2.75f, pours_cup },
                        { 3.25f, CUP_LIES_M } };
    things->ladle = along_keys(hand, 7, s);
    things->cup = along_keys(cup, 7, s);
    const Vec3 stick = vec3_norm(vec3_sub(things->cup, things->ladle));
    const float holds = eased(0, 0.5f, s) * (1 - eased(3.3f, 3.7f, s));
    if (whet->has_blade) {
        hands_on_blade(out, whet_pose_contact_m(whet), false);
    }
    out->palm[SIDE_LEFT] = vec3_lerp(out->palm[SIDE_LEFT], things->ladle, holds);
    out->fingers[SIDE_LEFT] = vec3_norm(vec3_lerp(out->fingers[SIDE_LEFT], stick, 0.8f * holds));
}

static Vec3 along_keys(const WayKey *keys, int32_t count, float s) {
    int32_t to = 0;
    while (to < count - 1 && s > keys[to].at_s) {
        to++;
    }
    const WayKey *a = &keys[to > 0 ? to - 1 : 0], *b = &keys[to];
    return vec3_lerp(a->at, b->at, a == b ? 1 : eased(a->at_s, b->at_s, s));
}

/* 0 .. 1 along the way of least jerk */
static float eased(float from_s, float to_s, float s) {
    return glide_axis((Glide){ 0, 0, 0 }, 1, 0, clampf((s - from_s) / (to_s - from_s), 0, 1)).at;
}

static Vec3 way_of(const Whetstone *whet, Vec3 way) {
    const Vec2 over = vec2_rot((Vec2){ way.x, way.y }, whet->heading_rad);
    return (Vec3){ over.x, over.y, way.z };
}

static BodyAxes axes_of(const Whetstone *whet, const BodyAxes *axes) {
    return (BodyAxes){ way_of(whet, axes->fwd), way_of(whet, axes->left), way_of(whet, axes->up) };
}

static BodyAxes bent(const Whetstone *whet, float forward, float to_left) {
    const Vec3 up = way_of(whet, (Vec3){ sinf(forward), 0, cosf(forward) });
    return body_axes(up, whet->heading_rad + to_left, 0);
}

static Frame frame_of(const Whetstone *whet, const WhetPosture *posture) {
    const float aside_m = KNEE_ASIDE_M - HALF_HIPS_M, up_m = HIPS_UP_M + posture->rock_m;
    const float thigh2 = THIGH_M * THIGH_M - aside_m * aside_m;
    const float rests_m = HIPS_UP_M - KNEE_UP_M, over_m = up_m - KNEE_UP_M;
    const float knee_m = sqrtf(thigh2 - rests_m * rests_m);
    const float in_m = KNEE_ASIDE_M - ANKLE_ASIDE_M, down_m = KNEE_UP_M - ANKLE_UP_M;
    const float ankle_m = knee_m - sqrtf(SHANK_M * SHANK_M - in_m * in_m - down_m * down_m);
    const Vec3 hips = { knee_m - sqrtf(thigh2 - over_m * over_m), 0, up_m };
    Frame frame = { .pelvis = whetstone_place(whet, hips),
                    .hips = bent(whet, 0.30f * posture->lean, 0),
                    .chest = bent(whet, posture->lean, posture->twist),
                    .head = bent(whet, posture->lean + posture->bow, 0.4f * posture->twist) };
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        const float out_m = side_sign(side) * ANKLE_ASIDE_M;
        const Vec3 ankle = { ankle_m, out_m, ANKLE_UP_M };
        const Vec3 ball = { ankle_m - BALL_BACK_M, 0.6f * out_m, BALL_UP_M };
        const Vec3 toe = { ball.x - TOE_BACK_M, 0.5f * out_m, 0.5f * BALL_UP_M };
        frame.ankle[side] = whetstone_place(whet, ankle);
        frame.ball[side] = whetstone_place(whet, ball);
        frame.toe[side] = whetstone_place(whet, toe);
        frame.palm[side] = whetstone_place(whet, posture->palm[side]);
        frame.fingers[side] = way_of(whet, posture->fingers[side]);
    }
    return frame;
}

static Frame frame_standing(const Skeleton *stood) {
    Frame frame = { stood->joint[JOINT_PELVIS], stood->pelvis, stood->chest, stood->head, .palm = { { 0 } } };
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        const Vec3 wrist = stood->joint[JOINT_WRIST + side], tip = stood->joint[JOINT_HAND + side];
        frame.palm[side] = vec3_lerp(wrist, tip, 0.5f);
        frame.fingers[side] = vec3_norm(vec3_sub(tip, wrist));
        frame.ankle[side] = stood->joint[JOINT_ANKLE + side];
        frame.ball[side] = stood->joint[JOINT_BALL + side];
        frame.toe[side] = stood->joint[JOINT_TOE + side];
    }
    return frame;
}

static BodyAxes axes_between(const BodyAxes *a, const BodyAxes *b, float share) {
    return body_axes_from(vec3_lerp(a->left, b->left, share), vec3_lerp(a->up, b->up, share));
}

/* The right foot goes first and the left one after it. */
static Frame frame_between(const Frame *a, const Frame *b, float share) {
    Frame frame = { vec3_lerp(a->pelvis, b->pelvis, share),
                    axes_between(&a->hips, &b->hips, share),
                    axes_between(&a->chest, &b->chest, share),
                    axes_between(&a->head, &b->head, share),
                    .palm = { { 0 } } };
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        const float late = side == SIDE_LEFT ? 0.12f : 0;
        const float part = 1 - eased(0.05f + late, 0.80f + late, 1 - share);
        frame.palm[side] = vec3_lerp(a->palm[side], b->palm[side], share);
        frame.fingers[side] = vec3_norm(vec3_lerp(a->fingers[side], b->fingers[side], share));
        const Vec3 lift = { 0, 0, 0.16f * part * (1 - part) };
        frame.ankle[side] = vec3_add(vec3_lerp(a->ankle[side], b->ankle[side], part), lift);
        frame.ball[side] = vec3_add(vec3_lerp(a->ball[side], b->ball[side], part), lift);
        frame.toe[side] = vec3_add(vec3_lerp(a->toe[side], b->toe[side], part), lift);
    }
    return frame;
}

static void pose_trunk(const Frame *frame, Skeleton *body) {
    Vec3 *joint = body->joint;
    body->pelvis = frame->hips;
    body->chest = frame->chest;
    body->head = frame->head;
    joint[JOINT_PELVIS] = frame->pelvis;
    const Vec3 spine = vec3_norm(vec3_add(body->pelvis.up, body->chest.up));
    joint[JOINT_WAIST] = vec3_add(frame->pelvis, vec3_scale(spine, WAIST_TO_PELVIS_M));
    joint[JOINT_NECK] = vec3_add(joint[JOINT_WAIST], vec3_scale(body->chest.up, WAIST_TO_NECK_M));
    joint[JOINT_HEAD] = vec3_add(joint[JOINT_NECK], vec3_scale(body->head.up, NECK_TO_HEAD_M));
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        const Vec3 at = { 0, side_sign(side) * HALF_SHOULDERS_M, SHOULDER_UP_M };
        joint[JOINT_SHOULDER + side] =
            vec3_add(joint[JOINT_NECK], body_axes_vector(&body->chest, at));
    }
}

static void pose_legs(const Frame *frame, Skeleton *body) {
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        const Vec3 aside = vec3_scale(frame->hips.left, side_sign(side) * HALF_HIPS_M);
        const Vec3 hip = vec3_add(frame->pelvis, aside);
        const Vec3 ahead = body_axes_vector(&frame->hips, (Vec3){ 1, 0.1f * side_sign(side), 0 });
        body->joint[JOINT_HIP + side] = hip;
        body->joint[JOINT_ANKLE + side] = frame->ankle[side];
        body->joint[JOINT_KNEE + side] =
            limb_middle_joint(hip, frame->ankle[side], (LimbLengths){ THIGH_M, SHANK_M }, ahead);
        body->joint[JOINT_BALL + side] = frame->ball[side];
        body->joint[JOINT_TOE + side] = frame->toe[side];
    }
}

/* Returns by how much the arm is too short. */
static float pose_arm(const Frame *frame, int32_t side, float grip, Skeleton *body) {
    const Vec3 shoulder = body->joint[JOINT_SHOULDER + side];
    const Vec3 to = vec3_norm(vec3_sub(frame->palm[side], shoulder)); /* a fist goes on the arm */
    const Vec3 fingers = vec3_norm(vec3_lerp(frame->fingers[side], to, grip));
    const Vec3 arm = vec3_sub(vec3_sub(frame->palm[side], vec3_scale(fingers, PALM_M)), shoulder);
    const float far_m = vec3_len(arm), held_m = fminf(far_m, ARM_M);
    const Vec3 wrist = vec3_add(shoulder, vec3_scale(arm, held_m / fmaxf(far_m, 1e-6f)));
    /* the elbow hangs out and back; more so for a hand that is close to her, as at the sheath */
    const float near = 1 - smoothf(0.26f, 0.42f, far_m), out = side_sign(side);
    const Vec3 pole = body_axes_vector(
        &body->chest, (Vec3){ -0.45f - 0.55f * near, (0.60f - 0.42f * near) * out, -0.55f });
    body->joint[JOINT_WRIST + side] = wrist;
    body->joint[JOINT_ELBOW + side] =
        limb_middle_joint(shoulder, wrist, (LimbLengths){ UPPER_ARM_M, FOREARM_M }, pole);
    body->joint[JOINT_HAND + side] = vec3_add(wrist, vec3_scale(fingers, HAND_M));
    return far_m - held_m;
}

static void set_channel(HeroSword *sword, int32_t channel, float to, float dt_s) {
    sword->rate[channel] = (to - sword->channel[channel]) / dt_s;
    sword->channel[channel] = to;
}
