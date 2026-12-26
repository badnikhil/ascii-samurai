#include "hero_sit.h"

#include <math.h>
#include <string.h>

#include "fnv.h"
#include "hero_sword.h"
#include "rotation.h"

/* Sitting on her heels, metres from the ground under her hips: the lengths of her bones say the
 * rest. Chosen by eye beside pictures of seiza; two fists between the knees. */
#define HIPS_UP_M 0.245f
#define KNEE_ASIDE_M 0.115f
#define KNEE_UP_M 0.062f
#define ANKLE_ASIDE_M 0.055f
#define ANKLE_UP_M 0.052f
#define BALL_BACK_M 0.137f
#define BALL_UP_M 0.030f
#define TOE_BACK_M 0.050f
#define SHOULDER_UP_M (SHOULDER_HEIGHT_M - HIP_HEIGHT_M - WAIST_TO_PELVIS_M - WAIST_TO_NECK_M)
/* a calm breath: 13 a minute, in a little quicker than out */
#define BREATHS_HZ 0.22f
#define BREATH_UP_M 0.0065f
#define BREATH_BACK_RAD 0.012f
#define BREATH_SHOULDERS_M 0.006f
/* a hand on her thigh, from the ground under her hips: forward, aside, up */
static const Vec3 HAND_RESTS_M = { 0.205f, 0.128f, 0.268f };
static const Vec3 HAND_RESTS_WAY = { 0.88f, -0.30f, -0.42f }; /* the left one's fingers */
/* where her own sword lies: its guard, and the blade points back */
static const Vec3 SWORD_LIES_M = { 0.30f, -0.47f, 0.020f };
static const Vec3 SWORD_LIES_WAY = { -1.0f, -0.10f, 0 };

/* The catch. The fingers take the blade so far from the middle of her upright skull and from its
 * point: at the end a finger's breadth is left before the brim of a hat (hero_hat.h). */
#define UNDER_EYES_M 0.040f
#define FACE_TO_FINGERS_M 0.400f
#define THROUGH_M 0.075f
/* along the hand from the wrist, and towards the thumb: between the two fingers (hero_hand.c) */
#define NIP_ALONG_M 0.138f
#define NIP_ASIDE_M 0.0181f
#define REACH_S 0.17f  /* 0.7 m from her thigh, 7 m/s at the most */
#define READY_S 0.012f /* her hand is there so long before the steel */
#define NIP_S 0.004f
#define GIVES_M 0.045f /* her arm gives so far ... */
#define GIVES_S 0.028f /* ... at this moment */
#define DIPS_M 0.020f  /* and then the weight pulls it down before she holds it */
#define DROOPS_RAD \
    0.060f /* the hilt hangs a little: she holds 1.1 kg half a metre from its middle */
#define OFF_S 0.004f
#define TREMBLE_RAD 0.050f /* the blade, flat on: taste, as is how long it goes on */
#define TREMBLE_HZ 8.5f
#define TREMBLE_S 0.45f
#define SHIVER_RAD 0.020f
#define SHIVER_HZ 24.0f
#define SHIVER_S 0.16f
#define CHEST_GIVES_RAD 0.075f

typedef struct { /* what the blow does to hand and blade at a moment */
    float gives_m, dips_m, droops_rad, trembles_rad;
} Yield;

static void turn_on(Glide *way, float to, float *left_s, float dt_s);
static Vec3 on_her(const HeroSit *sit, Vec3 at);
static float breath_at(float time_s);
static Yield yield_at(float held_s);
static void pose_trunk(const HeroSit *sit, Skeleton *body);
static void pose_legs(const HeroSit *sit, Skeleton *body);
static void pose_arm(HeroSit *sit, Skeleton *body, int32_t side);
static SitHand hand_rests(const HeroSit *sit, int32_t side);
static SitHand hand_nips(const HeroSit *sit);
static Vec3 nip_place(const HeroSit *sit);
static KatanaPose blade_in_fingers(const HeroSit *sit, float through_m);
static void meet_katana(HeroSit *sit, ThrownKatana *katana, float dt_s);
static float least_jerk(float s);

void hero_sit_down(HeroSit *sit, Vec3 at, float heading_rad) {
    *sit = (HeroSit){ .sits = true,
                      .at = at,
                      .heading_rad = heading_rad,
                      .reach_s = -1,
                      .held_s = -1,
                      .to_thrower = { cosf(heading_rad), sinf(heading_rad), 0 } };
    const Vec3 way = vec3_norm(vec3_sub(on_her(sit, SWORD_LIES_WAY), at));
    sit->laid =
        (KatanaPose){ on_her(sit, SWORD_LIES_M),
                      body_axes_from((Vec3){ 0, 0, 1 }, vec3_cross(way, (Vec3){ 0, 0, 1 })) };
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        sit->hand[side] = sit->hand_prev[side] = hand_rests(sit, side);
    }
}

KatanaThrow hero_sit_throw_at(HeroSit *sit, float from_rad, float speed_mps, float flight_s) {
    const float way_rad = sit->heading_rad + from_rad;
    sit->to_thrower = (Vec3){ cosf(way_rad), sinf(way_rad), 0 };
    sit->reach_s = sit->held_s = -1;
    /* a turn about its own blade that nobody sees in so short a time, and its point sinks with the
     * bow of its way */
    const Vec3 along = vec3_scale(sit->to_thrower, -1);
    const Vec3 spin =
        vec3_add(vec3_scale(along, 2.5f),
                 vec3_scale(vec3_cross(along, (Vec3){ 0, 0, 1 }), -9.81f / speed_mps));
    return (KatanaThrow){ blade_in_fingers(sit, 0), speed_mps, flight_s, spin };
}

void hero_sit_step(HeroSit *sit, Skeleton *body, ThrownKatana *katana, float dt_s) {
    sit->time_s += dt_s;
    memcpy(sit->hand_prev, sit->hand, sizeof sit->hand);
    if (sit->eyes_s > 0) {
        const float way = sit->eyes_to - sit->eyes_open, most = dt_s / sit->eyes_s;
        sit->eyes_open += clampf(way, -most, most);
    }
    turn_on(&sit->look, sit->look_to, &sit->look_left_s, dt_s);
    turn_on(&sit->bow, sit->bow_to, &sit->bow_left_s, dt_s);
    meet_katana(sit, katana, dt_s);
    pose_trunk(sit, body);
    pose_legs(sit, body);
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        pose_arm(sit, body, side);
    }
    if (sit->held_s >= 0) {
        const float slows = clampf(1 - sit->held_s * sit->hit_mps / (2 * THROUGH_M), 0, 1);
        KatanaPose pose = blade_in_fingers(sit, THROUGH_M * (1 - slows * slows));
        const float left = expf(-sit->held_s / OFF_S);
        const Vec3 turn = vec3_scale(sit->off_turn, left);
        pose.guard = vec3_add(pose.guard, vec3_scale(sit->off, left));
        pose.axes = body_axes_from(rotation_apply(turn, pose.axes.left),
                                   rotation_apply(turn, pose.axes.up));
        katana_hold(katana, &pose);
    }
}

static void turn_on(Glide *way, float to, float *left_s, float dt_s) {
    if (*left_s <= dt_s) {
        return;
    }
    const float s = *left_s;
    const Glide from = { way->at, way->vel * s, way->acc * s * s };
    const Glide next = glide_axis(from, to, 0, dt_s / s);
    *way = (Glide){ next.at, next.vel / s, next.acc / (s * s) };
    *left_s -= dt_s;
}

void hero_sit_bow(HeroSit *sit, float rad, float in_s) {
    sit->bow_to = rad;
    sit->bow_left_s = in_s;
}

void hero_sit_eyes(HeroSit *sit, float open, float in_s) {
    sit->eyes_to = open;
    sit->eyes_s = in_s;
}

void hero_sit_look(HeroSit *sit, float left_rad, float in_s) {
    sit->look_to = left_rad;
    sit->look_left_s = in_s;
}

SitHand hero_sit_hand_at(const HeroSit *sit, int32_t side, float alpha) {
    const SitHand *a = &sit->hand_prev[side], *b = &sit->hand[side];
    return (SitHand){ body_axes_from(vec3_lerp(a->axes.left, b->axes.left, alpha),
                                     vec3_lerp(a->axes.up, b->axes.up, alpha)),
                      lerpf(a->two, b->two, alpha), lerpf(a->nips, b->nips, alpha),
                      lerpf(a->cups, b->cups, alpha), lerpf(a->grips, b->grips, alpha) };
}

/* her joints are in the hash of the gait, the blade in its own */
uint32_t hero_sit_hash(const HeroSit *sit) {
    const uint8_t sits = sit->sits;
    const float state[] = { sit->at.x,         sit->at.y,        sit->at.z,    sit->heading_rad,
                            sit->time_s,       sit->eyes_open,   sit->look.at, sit->look.vel,
                            sit->look_to,      sit->bow.at,      sit->reach_s, sit->held_s,
                            sit->to_thrower.x, sit->to_thrower.y };
    return fnv1a_bytes(fnv1a_bytes(FNV1A_OFFSET_BASIS, &sits, sizeof sits), state, sizeof state);
}

/* (forward, left, up) from the ground under her hips */
static Vec3 on_her(const HeroSit *sit, Vec3 at) {
    const float c = cosf(sit->heading_rad), s = sinf(sit->heading_rad);
    return vec3_add(sit->at, (Vec3){ at.x * c - at.y * s, at.x * s + at.y * c, at.z });
}

/* 0 out .. 1 in */
static float breath_at(float time_s) {
    const float turn = TAU_F * BREATHS_HZ * time_s;
    return 0.5f - 0.5f * cosf(turn - 0.35f * sinf(turn));
}

static Yield yield_at(float held_s) {
    if (held_s <= 0) {
        return (Yield){ 0 };
    }
    const float t = held_s, blow = t / GIVES_S;
    const float hangs = 1 - expf(-4 * t) * (cosf(9 * t) + 4.0f / 9 * sinf(9 * t));
    return (Yield){
        GIVES_M * blow * expf(1 - blow),
        DIPS_M * (1 - expf(-t / 0.06f)) * (0.35f + 0.65f * expf(-t / 0.35f)),
        DROOPS_RAD * hangs,
        TREMBLE_RAD * expf(-t / TREMBLE_S) * sinf(TAU_F * TREMBLE_HZ * t) +
            SHIVER_RAD * expf(-t / SHIVER_S) * sinf(TAU_F * SHIVER_HZ * t),
    };
}

static void pose_trunk(const HeroSit *sit, Skeleton *body) {
    const float in = breath_at(sit->time_s), heading = sit->heading_rad;
    const Yield yield = yield_at(sit->held_s);
    const float turned = CHEST_GIVES_RAD * yield.gives_m / GIVES_M;
    const float reach = least_jerk(sit->reach_s / REACH_S);
    const float back = -BREATH_BACK_RAD * in - 0.3f * turned;
    const Vec3 fwd = { cosf(heading), sinf(heading), 0 };
    const Vec3 up = { fwd.x * back, fwd.y * back, 1 };
    body->pelvis = body_axes((Vec3){ 0, 0, 1 }, heading, 0);
    /* her right shoulder goes along with the arm that sets out, and back with the blow */
    body->chest = body_axes(up, heading + 0.05f * reach + turned, 0);
    const float looks = heading + sit->look.at, bowed = tanf(sit->bow.at) + 0.4f * back;
    body->head = body_axes((Vec3){ cosf(looks) * bowed, sinf(looks) * bowed, 1 }, looks, 0);
    Vec3 *joint = body->joint;
    joint[JOINT_PELVIS] = vec3_add(sit->at, (Vec3){ 0, 0, HIPS_UP_M });
    joint[JOINT_WAIST] =
        vec3_add(joint[JOINT_PELVIS],
                 vec3_scale(vec3_norm(vec3_add(body->pelvis.up, up)), WAIST_TO_PELVIS_M));
    joint[JOINT_NECK] = vec3_add(joint[JOINT_WAIST],
                                 vec3_scale(body->chest.up, WAIST_TO_NECK_M + BREATH_UP_M * in));
    joint[JOINT_HEAD] = vec3_add(joint[JOINT_NECK], vec3_scale(body->head.up, NECK_TO_HEAD_M));
}

static void pose_legs(const HeroSit *sit, Skeleton *body) {
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        const float out = side_sign(side), hip_m = out * HALF_HIPS_M;
        const float over_m = HIPS_UP_M - KNEE_UP_M, aside_m = KNEE_ASIDE_M - HALF_HIPS_M;
        const float knee_m = sqrtf(THIGH_M * THIGH_M - over_m * over_m - aside_m * aside_m);
        const float in_m = KNEE_ASIDE_M - ANKLE_ASIDE_M, down_m = KNEE_UP_M - ANKLE_UP_M;
        const float ankle_m = knee_m - sqrtf(SHANK_M * SHANK_M - in_m * in_m - down_m * down_m);
        const Vec3 at[] = { { 0, hip_m, HIPS_UP_M },
                            { knee_m, out * KNEE_ASIDE_M, KNEE_UP_M },
                            { ankle_m, out * ANKLE_ASIDE_M, ANKLE_UP_M },
                            { ankle_m - BALL_BACK_M, 0.6f * out * ANKLE_ASIDE_M, BALL_UP_M },
                            { ankle_m - BALL_BACK_M - TOE_BACK_M, 0.5f * out * ANKLE_ASIDE_M,
                              0.5f * BALL_UP_M } };
        for (int32_t i = 0; i < 5; i++) {
            body->joint[JOINT_HIP + i * SIDE_COUNT + side] = on_her(sit, at[i]);
        }
    }
}

static void pose_arm(HeroSit *sit, Skeleton *body, int32_t side) {
    const float out = side_sign(side), in = breath_at(sit->time_s);
    const float reach = side == SIDE_RIGHT ? least_jerk(sit->reach_s / REACH_S) : 0;
    const Vec3 shoulder =
        vec3_add(body->joint[JOINT_NECK],
                 body_axes_vector(&body->chest, (Vec3){ 0, out * HALF_SHOULDERS_M,
                                                        SHOULDER_UP_M + BREATH_SHOULDERS_M * in }));
    SitHand hand = hand_rests(sit, side);
    Vec3 wrist = on_her(sit, (Vec3){ HAND_RESTS_M.x, out * HAND_RESTS_M.y, HAND_RESTS_M.z });
    /* elbows out a little and back; the one that is raised hangs under its hand */
    Vec3 pole = body_axes_vector(&body->pelvis, (Vec3){ -0.55f, 0.62f * out, -0.35f });
    if (reach > 0) {
        const SitHand nips = hand_nips(sit);
        const Vec3 turn = rotation_between(&hand.axes, &nips.axes);
        const Vec3 aside = vec3_scale(nips.axes.left, NIP_ASIDE_M * out);
        const Vec3 there =
            vec3_sub(vec3_sub(nip_place(sit), aside), vec3_scale(nips.axes.fwd, NIP_ALONG_M));
        /* first out beside her and then straight up, not across her */
        const Vec3 beside = { there.x, there.y, lerpf(wrist.z, there.z, 0.25f) };
        wrist = vec3_lerp(vec3_lerp(wrist, beside, reach), vec3_lerp(beside, there, reach), reach);
        hand.axes = body_axes_from(rotation_apply(vec3_scale(turn, reach), hand.axes.left),
                                   rotation_apply(vec3_scale(turn, reach), hand.axes.up));
        hand.two = least_jerk(1.6f * reach);
        hand.nips = clampf(sit->held_s / NIP_S, 0, 1);
        const Vec3 under = body_axes_vector(&body->pelvis, (Vec3){ 0.15f, 1.0f * out, -0.75f });
        pole = vec3_lerp(pole, under, reach);
    }
    body->joint[joint_of(JOINT_SHOULDER, side)] = shoulder;
    body->joint[joint_of(JOINT_ELBOW, side)] =
        limb_middle_joint(shoulder, wrist, (LimbLengths){ UPPER_ARM_M, FOREARM_M }, pole);
    body->joint[joint_of(JOINT_WRIST, side)] = wrist;
    body->joint[joint_of(JOINT_HAND, side)] = vec3_add(wrist, vec3_scale(hand.axes.fwd, HAND_M));
    sit->hand[side] = hand;
}

static SitHand hand_rests(const HeroSit *sit, int32_t side) {
    const float out = side_sign(side);
    const Vec3 at =
        on_her(sit, (Vec3){ HAND_RESTS_WAY.x, out * HAND_RESTS_WAY.y, HAND_RESTS_WAY.z });
    const Vec3 fingers = vec3_norm(vec3_sub(at, sit->at));
    const Vec3 over = vec3_sub(on_her(sit, (Vec3){ 0.42f, 0.10f * out, 0.90f }), sit->at);
    return (SitHand){ body_axes_from(vec3_cross(fingers, over), vec3_scale(over, -1)), 0, 0, 0, 0 };
}

/* The palm looks to the thrower and the fingers up: the blade comes in between two of them, its
 * edge away from the palm. */
static SitHand hand_nips(const HeroSit *sit) {
    const Yield yield = yield_at(sit->held_s);
    const Vec3 up = { 0, 0, 1 }, left = vec3_cross(sit->to_thrower, up);
    /* the wrist goes with half of what the blade does */
    const Vec3 turn = vec3_scale(left, -0.5f * yield.droops_rad);
    return (SitHand){ body_axes_from(left, rotation_apply(turn, sit->to_thrower)), 1, 1, 0, 0 };
}

/* where the blade is held, on a line with her eyes */
static Vec3 nip_place(const HeroSit *sit) {
    const Yield yield = yield_at(sit->held_s);
    const float eyes_m = HIPS_UP_M + WAIST_TO_PELVIS_M + WAIST_TO_NECK_M + NECK_TO_HEAD_M;
    const Vec3 back = vec3_scale(sit->to_thrower, FACE_TO_FINGERS_M - yield.gives_m);
    return vec3_add(sit->at, (Vec3){ back.x, back.y, eyes_m - UNDER_EYES_M - yield.dips_m });
}

/* the point has come so far through between them */
static KatanaPose blade_in_fingers(const HeroSit *sit, float through_m) {
    const Yield yield = yield_at(sit->held_s);
    const Vec3 up = { 0, 0, 1 }, along = vec3_scale(sit->to_thrower, -1);
    const Vec3 droop = vec3_scale(vec3_cross(up, sit->to_thrower), yield.droops_rad);
    const Vec3 tremble = vec3_scale(up, yield.trembles_rad);
    const Vec3 fwd = rotation_apply(droop, rotation_apply(tremble, along));
    const Vec3 edge = rotation_apply(droop, up);
    KatanaPose pose = { .axes = body_axes_from(vec3_cross(edge, fwd), edge) };
    const float along_m = BLADE_M - through_m;
    pose.guard =
        vec3_sub(nip_place(sit),
                 body_axes_vector(&pose.axes, (Vec3){ along_m, 0, katana_curve_m(along_m) }));
    return pose;
}

/* She hears it: her hand sets out when the point is REACH_S away. The moment it is there lies
 * within a step, and all that follows is counted from that moment. */
static void meet_katana(HeroSit *sit, ThrownKatana *katana, float dt_s) {
    if (sit->reach_s >= 0) {
        sit->reach_s += dt_s;
    }
    if (sit->held_s >= 0) {
        sit->held_s += dt_s;
        return;
    }
    if (katana->state != KATANA_FLIES) {
        return;
    }
    const float left_m =
        vec3_dot(vec3_sub(katana_tip(&katana->pose), nip_place(sit)), sit->to_thrower);
    const float comes_mps = fmaxf(-vec3_dot(katana->vel_mps, sit->to_thrower), 1);
    if (sit->reach_s < 0 && left_m < (REACH_S + READY_S) * comes_mps) {
        sit->reach_s = REACH_S + READY_S - left_m / comes_mps;
    }
    if (left_m <= 0) {
        sit->held_s = -left_m / comes_mps;
        sit->hit_mps = comes_mps;
        const KatanaPose there = blade_in_fingers(sit, -left_m);
        sit->off = vec3_sub(katana->pose.guard, there.guard);
        sit->off_turn = rotation_between(&there.axes, &katana->pose.axes);
    }
}

/* the way of a hand from rest to rest, 0..1 (Flash and Hogan 1985) */
static float least_jerk(float s) {
    const float t = clampf(s, 0, 1);
    return t * t * t * (10 + t * (-15 + 6 * t));
}
