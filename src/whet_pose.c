#include "whet_pose.h"

#include <math.h>
#include <string.h>

#include "clock.h"
#include "glide.h"
#include "hero_sword_axes.h"
#include "hero_sword_place.h"
#include "rotation.h"

#define SHOULDER_UP_M (SHOULDER_HEIGHT_M - HIP_HEIGHT_M - WAIST_TO_PELVIS_M - WAIST_TO_NECK_M)
#define PALM_M (0.5f * HAND_M)
#define ARM_M (0.995f * (UPPER_ARM_M + FOREARM_M))

/* The blade lies aslant over the stone and goes over it from near its point to near the guard. */
#define YAW_RAD 0.44f
#define YAWS_RAD 0.10f
#define HILT_HIGHER 0.075f /* a tangent: her fist has room over the stand */
#define FROM_M 0.55f
#define TO_M 0.13f
#define STONE_WAY_M 0.062f /* and along the stone, each way from its middle */
#define FINGERS_ON_M 0.050f /* those of her left hand press it down, so far beyond the stone */
#define LEADS_S 0.13f /* hips and shoulders are so far ahead of the hands */

#define TO_EYE_RAD 0.46f /* held up it is turned so far towards whoever looks at her from ahead */

#define GATHERS_S 0.55f /* from the end of one thing into the next */

/* stone and stand come out of the fold of her robe; the ladle leans on the stand */
static const Vec3 IN_ROBE_M = { 0.17f, -0.03f, 0.66f };
static const Vec3 LADLE_LIES_M = { 0.52f, -0.030f, 0.37f }, CUP_LIES_M = { 0.70f, 0.20f, 0.04f };

typedef struct {
    float at_s;
    Vec3 at;
} WayKey;

typedef struct { /* in the world */
    Vec3 palm, fingers;
} Reach;

static float eased(float from_s, float to_s, float s);
static Vec3 along_keys(const WayKey *keys, int32_t count, float s);
static Vec3 way_of(const Whetstone *whet, Vec3 way);
static BodyAxes axes_of(const Whetstone *whet, const BodyAxes *axes);
static float drawn_s(const Whetstone *whet);
static KatanaPose on_stone(const Whetstone *whet, float along, float turn, float lift_m);
static KatanaPose held_up(const Whetstone *whet);
static KatanaPose pose_between(const KatanaPose *a, const KatanaPose *b, float share);
static void trunk_for(const Whetstone *whet, WhetPosture *out);
static void hands_rest(const WhetPose *pose, const Whetstone *whet, const HeroSit *sit,
                       WhetPosture *out);
static void hands_on_blade(WhetPosture *out, float on_m, bool from_below);
static void hands_set_stone(float s, WhetPosture *out, WhetThings *things);
static void hands_wet(const Whetstone *whet, WhetPosture *out, WhetThings *things);
static void hands_for(const Whetstone *whet, WhetPosture *to, WhetThings *things);
static Vec3 to_seat(const Whetstone *whet, Vec3 at);
static void turn_trunk(const WhetPosture *posture, Skeleton *body);
static float pose_arm(const Reach *reach, int32_t side, float grip, Skeleton *body);
static void set_channel(HeroSword *sword, int32_t channel, float to, float dt_s);
static void hold_blade(WhetPose *pose, const Whetstone *whet, const WhetHer *her, float share,
                       float dt_s);

void whet_pose_begin(WhetPose *pose, const Whetstone *whet, Vec2 spot) {
    *pose = (WhetPose){ .doing = whet->doing };
    hero_kneel_begin(&pose->kneel, spot, whet->heading_rad, whet->water_m + whet->at.z);
}

float whet_pose_contact_m(const Whetstone *whet) {
    return lerpf(FROM_M, TO_M, 0.5f * (whet->along + 1));
}

void whet_pose_step(WhetPose *pose, const Whetstone *whet, const WhetHer *her,
                    const SwordSurroundings *around, float dt_s) {
    Skeleton *body = &her->gait->body;
    WhetPosture to = { 0 }, *now = &pose->now;
    if (pose->doing != whet->doing) {
        pose->from = *now;
        pose->had_blade = whet->has_blade && pose->doing != WHET_RESTS;
        pose->doing = whet->doing;
    }
    const bool is_down = whet->doing != WHET_KNEELS && whet->doing != WHET_RISES;
    const float share = eased(0, GATHERS_S, whet->doing_s);
    const WhetPosture *from = &pose->from;
    trunk_for(whet, &to);
    now->lean = lerpf(from->lean, to.lean, share);
    now->twist = lerpf(from->twist, to.twist, share);
    now->bow = lerpf(from->bow, to.bow, share);
    if (is_down) { /* her back is asked for here, all below it is as she always kneels */
        pose->kneel.lean_rad = now->lean;
        pose->kneel.lean_radps = 0;
    }
    hero_kneel_step(&pose->kneel, &(KneelWish){ .holds = false }, dt_s);
    hero_kneel_pose(&pose->kneel, her->gait, her->sit, dt_s);
    hands_rest(pose, whet, her->sit, &to);
    pose->things_prev = pose->things;
    if (!is_down) {
        *now = to;
        now->twist = now->bow = 0;
        now->lean = pose->kneel.lean_rad;
        pose->things.has_stand = pose->things.has_stone = 0;
        hero_sword_hold(her->sword, body, around, dt_s);
        return;
    }
    hands_for(whet, &to, &pose->things);
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        now->palm[side] = vec3_lerp(from->palm[side], to.palm[side], share);
        now->fingers[side] = vec3_norm(vec3_lerp(from->fingers[side], to.fingers[side], share));
        now->inward[side] = vec3_norm(vec3_lerp(from->inward[side], to.inward[side], share));
    }
    now->blade = to.blade;
    turn_trunk(now, body);
    Reach reach[SIDE_COUNT];
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        reach[side] = (Reach){ whetstone_place(whet, now->palm[side]),
                               way_of(whet, now->fingers[side]) };
    }
    float grip = 0, on_mouth = 0;
    if (whet->has_blade) {
        hold_blade(pose, whet, her, share, dt_s);
        const HeroSword *sword = her->sword;
        grip = sword->channel[SWORD_RIGHT];
        on_mouth = sword->channel[SWORD_LEFT_MOUTH];
        const Vec3 fist =
            vec3_sub(sword->sweep.base, vec3_scale(sword->axes.fwd, RIGHT_GRIP_M));
        const Vec3 mouth = vec3_add(sword->sheath.mouth, vec3_scale(sword->sheath.to_tip, 0.03f));
        reach[SIDE_RIGHT].palm = vec3_lerp(reach[SIDE_RIGHT].palm, fist, grip);
        reach[SIDE_LEFT].palm = vec3_lerp(reach[SIDE_LEFT].palm, mouth, on_mouth);
    }
    pose->short_m = fmaxf(pose_arm(&reach[SIDE_LEFT], SIDE_LEFT, 0, body),
                          pose_arm(&reach[SIDE_RIGHT], SIDE_RIGHT, grip, body));
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        const Vec3 in = way_of(whet, now->inward[side]);
        her->sit->hand[side] =
            (SitHand){ .axes = body_axes_from(vec3_cross(in, reach[side].fingers), in),
                       .cups = side == SIDE_LEFT ? pose->things.held : 0,
                       .grips = side == SIDE_RIGHT ? grip : on_mouth };
    }
    if (!whet->has_blade) {
        if (her->sword->channel[SWORD_RIGHT] > 0) { /* it has just gone home */
            hero_sword_put_on(her->sword, body);
        }
        hero_sword_hold(her->sword, body, around, dt_s);
    }
}

/* The sword in the world, and how far her hands are on it. Up to the moment its point leaves the
 * sheath it stays in the line of that. */
static void hold_blade(WhetPose *pose, const Whetstone *whet, const WhetHer *her, float share,
                       float dt_s) {
    HeroSword *sword = her->sword;
    const Skeleton *body = &her->gait->body;
    const float s = drawn_s(whet);
    set_channel(sword, SWORD_RIGHT, eased(0.35f, 0.75f, s), dt_s);
    set_channel(sword, SWORD_LEFT_MOUTH, eased(0.35f, 0.75f, s) * (1 - eased(1.75f, 2.1f, s)),
                dt_s);
    set_channel(sword, SWORD_SHEATH_TURN, eased(0.3f, 1.2f, s) * (1 - eased(1.9f, 2.7f, s)), dt_s);
    set_channel(sword, SWORD_OUT, (BLADE_M + 0.02f) * eased(0.75f, 1.8f, s), dt_s);
    const SwordHold in_line = hero_sword_wanted_hold(sword, body);
    const KatanaPose slides = {
        vec3_add(hero_shoulders_middle(body),
                 body_axes_vector(&body->chest, in_line.base)),
        axes_from_within(&body->chest, &in_line.axes),
    };
    const KatanaPose *to = &pose->now.blade;
    KatanaPose there = *to;
    if (pose->had_blade && s >= whetstone_lasts_s(WHET_DRAWS)) {
        there = pose_between(&pose->from.blade, to, share);
    }
    pose->now.blade = there;
    there = (KatanaPose){ whetstone_place(whet, there.guard), axes_of(whet, &there.axes) };
    const KatanaPose now = pose_between(&slides, &there, eased(1.75f, 2.8f, s));
    hero_sword_follow(sword, body, now.guard, &now.axes, false);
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
    const Vec3 way = vec3_norm((Vec3){ 0.25f, 0.80f, -0.57f });
    const Vec3 fwd = rotation_apply((Vec3){ 0, whet->pitch_rad, 0 }, way);
    const Vec3 level = vec3_norm(vec3_cross((Vec3){ 0, 0, 1 }, fwd));
    const Vec3 up = vec3_cross(fwd, level);
    const float roll = whet->roll_rad - TO_EYE_RAD + (whet->side ? PI_F : 0);
    const Vec3 flat = vec3_add(vec3_scale(up, cosf(roll)), vec3_scale(level, sinf(roll)));
    return (KatanaPose){ { 0.300f, -0.170f, 0.800f }, body_axes_from(flat, vec3_cross(fwd, flat)) };
}

static KatanaPose pose_between(const KatanaPose *a, const KatanaPose *b, float share) {
    const Vec3 turn = vec3_scale(rotation_between(&a->axes, &b->axes), share);
    return (KatanaPose){ vec3_lerp(a->guard, b->guard, share), axes_turned(&a->axes, turn) };
}

static void hands_for(const Whetstone *whet, WhetPosture *to, WhetThings *things) {
    things->has_stand = whet->has_stone;
    things->has_stone = whet->has_stone;
    things->stand = WHET_STAND_AT_M;
    things->stone = WHET_STAND_AT_M;
    things->stone.z = WHET_STONE_TOP_M - 2 * WHET_STONE_HALF_M.z;
    things->ladle = LADLE_LIES_M;
    things->cup = CUP_LIES_M;
    things->held = 0;
    to->blade = on_stone(whet, whet->along, (float)whet->side, 0);
    const float on_m = whet_pose_contact_m(whet);
    switch (whet->doing) {
    case WHET_SETS:
        hands_set_stone(whet->doing_s / whetstone_lasts_s(WHET_SETS), to, things);
        break;
    case WHET_PACKS:
        hands_set_stone(1 - whet->doing_s / whetstone_lasts_s(WHET_PACKS), to, things);
        break;
    case WHET_WETS:
        if (whet->has_blade) {
            to->blade = on_stone(whet, -0.9f, (float)whet->side, 0.07f);
        }
        hands_wet(whet, to, things);
        break;
    case WHET_DRAWS:
    case WHET_SHEATHES:
    case WHET_GRINDS: hands_on_blade(to, on_m, false); break;
    case WHET_TURNS: {
        const float s = whet->doing_s / whetstone_lasts_s(WHET_TURNS);
        const float lift_m = 0.11f * eased(0, 0.4f, s) * (1 - eased(0.6f, 1, s));
        to->blade = on_stone(whet, whet->along, fabsf((float)whet->side - eased(0.15f, 0.85f, s)),
                            lift_m);
        hands_on_blade(to, on_m, false);
        const Vec3 off = { -0.02f, 0.5f * lift_m, lift_m };
        to->palm[SIDE_LEFT] = vec3_add(to->palm[SIDE_LEFT], off);
        break;
    }
    case WHET_LOOKS:
        to->blade = held_up(whet);
        hands_on_blade(to, 0.50f, true);
        break;
    default: break;
    }
}

/* She pushes with her hips and her right shoulder and draws back with them; they are ahead of her
 * hands, and set off for the way back while those still come to rest. */
static void trunk_for(const Whetstone *whet, WhetPosture *out) {
    const float ahead = clampf(whet->along + LEADS_S * whet->along_per_s, -1.1f, 1.1f);
    const float s = whet->doing_s, bows = eased(0.5f, 1.2f, s) * (1 - eased(2.7f, 3.4f, s));
    switch (whet->doing) {
    case WHET_SETS:
    case WHET_PACKS: *out = (WhetPosture){ .lean = 0.72f, .twist = 0.05f, .bow = 0.72f }; break;
    case WHET_WETS:
        *out = (WhetPosture){ .lean = 0.72f + 0.26f * bows, .twist = -0.20f * bows, .bow = 0.72f };
        break;
    case WHET_DRAWS:
    case WHET_SHEATHES:
    case WHET_TURNS:
    case WHET_GRINDS:
        *out = (WhetPosture){ .lean = 0.74f + 0.16f * ahead,
                              .twist = 0.05f + 0.25f * ahead,
                              .bow = 0.86f + 0.05f * ahead };
        break;
    case WHET_LOOKS: *out = (WhetPosture){ .lean = 0.22f, .twist = -0.10f, .bow = 0.58f }; break;
    default: *out = (WhetPosture){ .lean = 0.20f, .bow = 0.45f }; break;
    }
}

/* where they lie when she only kneels (hero_kneel.h) */
static void hands_rest(const WhetPose *pose, const Whetstone *whet, const HeroSit *sit,
                       WhetPosture *out) {
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        const BodyAxes *axes = &sit->hand[side].axes;
        out->palm[side] = to_seat(whet, pose->kneel.palm[side]);
        out->fingers[side] = to_seat(whet, vec3_add(axes->fwd, whet->at));
        out->inward[side] = to_seat(whet, vec3_add(axes->up, whet->at));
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

/* s: 0 .. 1; out of the fold of her robe: with both hands the stand, then the stone onto it */
static void hands_set_stone(float s, WhetPosture *out, WhetThings *things) {
    const Vec3 stand = WHET_STAND_AT_M, high = { 0, 0, WHET_STAND_HALF_M.z };
    const Vec3 rest[] = { out->palm[SIDE_LEFT], out->palm[SIDE_RIGHT] };
    const Vec3 put = { stand.x - 0.02f, stand.y - 0.02f, WHET_STONE_TOP_M + 0.030f };
    const Vec3 above = { put.x, put.y, put.z + 0.07f };
    Vec3 holds[SIDE_COUNT], hugs[SIDE_COUNT];
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        const Vec3 by = { -0.02f, side_sign(side) * 0.085f, 0 };
        holds[side] = vec3_add(vec3_add(stand, high), by);
        hugs[side] = vec3_add(IN_ROBE_M, by);
    }
    const WayKey right[] = { { 0, rest[1] }, { 0.16f, hugs[1] }, { 0.38f, holds[1] },
                             { 0.42f, holds[1] }, { 0.58f, IN_ROBE_M }, { 0.76f, above },
                             { 0.84f, put }, { 1, rest[1] } };
    const WayKey left[] = { { 0, rest[0] }, { 0.16f, hugs[0] }, { 0.38f, holds[0] },
                            { 0.80f, holds[0] }, { 1, rest[0] } };
    const float works = eased(0, 0.12f, s) * (1 - eased(0.86f, 1, s));
    out->palm[SIDE_RIGHT] = along_keys(right, 8, s);
    out->palm[SIDE_LEFT] = along_keys(left, 5, s);
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        const float down = side == SIDE_RIGHT ? 3 * eased(0.55f, 0.7f, s) : 0;
        const Vec3 in = { 0, -side_sign(side), -down };
        out->fingers[side] =
            vec3_norm(vec3_lerp(out->fingers[side], (Vec3){ 0.9f, 0, -0.35f }, works));
        out->inward[side] = vec3_norm(vec3_lerp(out->inward[side], in, works));
    }
    things->has_stand = s > 0.16f;
    things->has_stone = s > 0.58f;
    if (s < 0.38f) {
        const Vec3 between = vec3_lerp(out->palm[SIDE_LEFT], out->palm[SIDE_RIGHT], 0.5f);
        things->stand = vec3_sub(vec3_add(between, (Vec3){ 0.02f, 0, 0 }), high);
    }
    if (s < 0.84f) {
        things->stone = vec3_sub(out->palm[SIDE_RIGHT], vec3_sub(put, things->stone));
    }
}

/* She takes the ladle, dips it into the water, tips it over the stone and lays it down again. */
static void hands_wet(const Whetstone *whet, WhetPosture *out, WhetThings *things) {
    const float s = whet->doing_s, water_m = whet->water_m;
    const Vec3 over = { 0.58f, 0.20f, 0.50f }, over_cup = { 0.84f, 0.25f, 0.22f };
    const Vec3 dips = { 0.62f, 0.22f, water_m + 0.29f };
    const Vec3 dips_cup = { 0.86f, 0.30f, water_m - 0.02f };
    const Vec3 pours = { 0.49f, 0.22f, 0.64f }, pours_cup = { 0.57f, -0.120f, 0.541f };
    const WayKey hand[] = { { 0.55f, LADLE_LIES_M }, { 1.05f, over }, { 1.30f, dips },
                            { 1.45f, dips },
                         { 2.0f, pours }, { 2.75f, pours }, { 3.25f, LADLE_LIES_M } };
    const WayKey cup[] = { { 0.55f, CUP_LIES_M }, { 1.05f, over_cup }, { 1.30f, dips_cup },
                        { 1.45f, dips_cup }, { 2.0f, pours_cup }, { 2.75f, pours_cup },
                        { 3.25f, CUP_LIES_M } };
    things->ladle = along_keys(hand, 7, s);
    things->cup = along_keys(cup, 7, s);
    const Vec3 stick = vec3_norm(vec3_sub(things->cup, things->ladle));
    const float holds = eased(0, 0.5f, s) * (1 - eased(3.3f, 3.7f, s));
    things->held = holds;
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

static Vec3 to_seat(const Whetstone *whet, Vec3 at) {
    const Vec3 off = vec3_sub(at, whet->at);
    const Vec2 over = vec2_rot((Vec2){ off.x, off.y }, -whet->heading_rad);
    return (Vec3){ over.x, over.y, off.z };
}

/* on top of how she kneels: her shoulders go with the stroke, her head looks at the steel */
static void turn_trunk(const WhetPosture *posture, Skeleton *body) {
    Vec3 *joint = body->joint;
    body->chest = axes_turned(&body->chest, vec3_scale(body->chest.up, posture->twist));
    const float heading = atan2f(-body->pelvis.left.x, body->pelvis.left.y);
    body->head = body_axes((Vec3){ cosf(heading) * tanf(posture->bow),
                                   sinf(heading) * tanf(posture->bow), 1 },
                           heading + 0.4f * posture->twist, 0);
    joint[JOINT_HEAD] = vec3_add(joint[JOINT_NECK], vec3_scale(body->head.up, NECK_TO_HEAD_M));
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        const Vec3 at = { 0, side_sign(side) * HALF_SHOULDERS_M, SHOULDER_UP_M };
        joint[JOINT_SHOULDER + side] =
            vec3_add(joint[JOINT_NECK], body_axes_vector(&body->chest, at));
    }
}

/* Returns by how much the arm is too short. */
static float pose_arm(const Reach *reach, int32_t side, float grip, Skeleton *body) {
    const Vec3 shoulder = body->joint[JOINT_SHOULDER + side];
    const Vec3 to = vec3_norm(vec3_sub(reach->palm, shoulder)); /* a fist goes on the arm */
    const Vec3 fingers = vec3_norm(vec3_lerp(reach->fingers, to, grip));
    const Vec3 arm = vec3_sub(vec3_sub(reach->palm, vec3_scale(fingers, PALM_M)), shoulder);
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
