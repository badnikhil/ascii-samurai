#include "rise.h"

#include <string.h>

#include "hero_shape.h"

/* shares of the whole time: on his side, on hands and knees, a foot under him, up */
static const float KEY_AT[RISE_KEYS] = { 0, 0.24f, 0.46f, 0.72f, 1 };
#define FACE_DOWN (-0.35f) /* he lies on his face already: no turning over */
#define KNEE_M 0.062f
#define PALM_M 0.060f
#define FASTEST_MPS 5.0f /* of a hand that catches hold */
#define ARM_REACHES 0.97f
#define SETTLES_FROM 0.78f /* of the way: later a hand has to leap into the pose */

enum { /* RisePose.part */
       HIPS,
       TO_WAIST,
       TO_NECK,
       TO_HEAD,
       PELVIS_LEFT,
       PELVIS_UP,
       CHEST_LEFT,
       CHEST_UP,
       HEAD_LEFT,
       HEAD_UP,
       WRIST, /* from here on by twos: left, right */
       ELBOW = WRIST + SIDE_COUNT,
       FINGERS = ELBOW + SIDE_COUNT,
       ANKLE = FINGERS + SIDE_COUNT,
       KNEE = ANKLE + SIDE_COUNT,
       BALL = KNEE + SIDE_COUNT,
       TOE = BALL + SIDE_COUNT,
       PARTS = TOE + SIDE_COUNT
};
typedef char parts_fit[PARTS == RISE_PARTS ? 1 : -1];

static RisePose taken_from(const Skeleton *body);
static void foot_lengths(const Skeleton *body, Vec2 out[SIDE_COUNT]);
static void build_from(const Rise *rise, const RisePose *pose, Skeleton *out);
static Vec3 along(Vec3 from, Vec3 way, float long_m);
static void settle(const Rise *rise, Skeleton *body, float share);
static RisePose on_his_side(const Rise *rise, const RisePose *lies, const RisePose *fours);
static RisePose on_hands_and_knees(const Rise *rise);
static RisePose on_one_knee(const Rise *rise, const Skeleton *to);
static void set_trunk(RisePose *pose, Vec3 up, Vec3 fwd, float bends);
static Vec3 bend_of(Vec3 root, Vec3 middle, Vec3 end, Vec3 otherwise);
static Vec3 within(Vec3 root, Vec3 end, float most_m);
static RisePose between(const Rise *rise, float at_s);

void rise_begin(Rise *rise, const Skeleton *lies, const BodyBuild *build, float ground_m,
                const Vec3 *hilt, float lasts_s) {
    *rise = (Rise){ .build = *build, .ground_m = ground_m, .pelvis = lies->joint[JOINT_PELVIS] };
    foot_lengths(lies, rise->sole_m[0]);
    const Vec3 spine = vec3_sub(lies->joint[JOINT_NECK], lies->joint[JOINT_PELVIS]);
    /* one who sits slumped has no way to lie: then the way he faces */
    Vec3 level = hypotf(spine.x, spine.y) > 0.1f ? spine : lies->pelvis.fwd;
    level.z = 0;
    rise->along = vec3_norm(level);
    if (hilt && vec3_len(vec3_sub(*hilt, rise->pelvis)) <
                    build->to_neck_m + build->upper_arm_m + build->forearm_m) {
        rise->hilt = *hilt;
        rise->takes_hilt = true;
    }
    const bool on_face = lies->chest.fwd.z < FACE_DOWN;
    const float from = on_face ? KEY_AT[1] : 0; /* that much sooner he is up */
    rise->key[0] = taken_from(lies);
    fall_begin(&rise->limbs, lies, (Vec3){ 0, 0, 0 }, build, 1);
    const RisePose fours = on_hands_and_knees(rise);
    if (!on_face) {
        rise->key[1] = on_his_side(rise, &rise->key[0], &fours);
        rise->at_s[1] = lasts_s * KEY_AT[1];
    }
    rise->count = on_face ? 4 : 5;
    rise->key[rise->count - 3] = fours;
    for (int32_t i = on_face ? 1 : 2; i < rise->count; i++) {
        rise->at_s[i] = lasts_s * (KEY_AT[i + 5 - rise->count] - from);
    }
}

Vec2 rise_place(const Rise *rise) {
    return (Vec2){ rise->pelvis.x + 0.16f * rise->along.x, rise->pelvis.y + 0.16f * rise->along.y };
}

float rise_share(const Rise *rise) {
    return clampf(rise->age_s / rise->at_s[rise->count - 1], 0, 1);
}

bool rise_has_hilt(const Rise *rise) {
    return rise->takes_hilt && rise->age_s >= rise->at_s[rise->count - 3];
}

bool rise_step(Rise *rise, const Skeleton *to, Skeleton *body, float dt_s) {
    rise->age_s += dt_s;
    const float share = rise_share(rise);
    if (share >= 1) {
        skeleton_begin_step(body);
        Skeleton up = *to;
        memcpy(up.prev, body->prev, sizeof up.prev);
        up.head_prev = body->head_prev;
        *body = up;
        return false;
    }
    rise->key[rise->count - 2] = on_one_knee(rise, to);
    rise->key[rise->count - 1] = taken_from(to);
    foot_lengths(to, rise->sole_m[1]);
    const RisePose now = between(rise, rise->age_s);
    Skeleton wants = *body;
    build_from(rise, &now, &wants);
    /* he gathers his strength, and is quick only then */
    const float most_mps = FASTEST_MPS * shape_smooth(-0.05f, 0.35f, rise->age_s);
    fall_lead(&rise->limbs, wants.joint, most_mps, body, rise->ground_m, dt_s);
    /* his head faces where he wants to look; the last of the way he settles into the pose */
    const float looks = shape_smooth(0.1f, 0.5f, share),
                settles = shape_smooth(SETTLES_FROM, 1, share);
    body->head = body_axes_from(vec3_lerp(body->head.left, wants.head.left, looks),
                                vec3_lerp(body->head.up, wants.head.up, looks));
    if (settles > 0) {
        settle(rise, body, settles);
    }
    return true;
}

/* by directions, not by joints: so his bones stay as long as they are */
static void settle(const Rise *rise, Skeleton *body, float share) {
    const RisePose *to = &rise->key[rise->count - 1];
    RisePose pose = taken_from(body);
    for (int32_t k = 0; k < RISE_PARTS; k++) {
        pose.part[k] = vec3_lerp(pose.part[k], to->part[k], share);
    }
    build_from(rise, &pose, body);
}

/* A smooth way through the keys (Hermite), at rest at both ends. */
static RisePose between(const Rise *rise, float at_s) {
    int32_t i = 0;
    while (i < rise->count - 2 && at_s > rise->at_s[i + 1]) {
        i++;
    }
    const float *when = rise->at_s, long_s = when[i + 1] - when[i];
    const float t = clampf((at_s - when[i]) / long_s, 0, 1), u = 1 - t;
    RisePose out;
    for (int32_t k = 0; k < RISE_PARTS; k++) {
        const Vec3 a = rise->key[i].part[k], b = rise->key[i + 1].part[k];
        Vec3 from = { 0, 0, 0 }, into = { 0, 0, 0 };
        if (i > 0) {
            from = vec3_scale(vec3_sub(b, rise->key[i - 1].part[k]),
                              long_s / (when[i + 1] - when[i - 1]));
        }
        if (i + 2 < rise->count) {
            into =
                vec3_scale(vec3_sub(rise->key[i + 2].part[k], a), long_s / (when[i + 2] - when[i]));
        }
        out.part[k] =
            vec3_add(vec3_add(vec3_scale(a, u * u * (1 + 2 * t)), vec3_scale(from, u * u * t)),
                     vec3_add(vec3_scale(b, t * t * (3 - 2 * t)), vec3_scale(into, -t * t * u)));
    }
    return out;
}

static RisePose taken_from(const Skeleton *body) {
    const Vec3 *j = body->joint;
    RisePose pose;
    Vec3 *part = pose.part;
    part[HIPS] = j[JOINT_PELVIS];
    part[TO_WAIST] = vec3_norm(vec3_sub(j[JOINT_WAIST], j[JOINT_PELVIS]));
    part[TO_NECK] = vec3_norm(vec3_sub(j[JOINT_NECK], j[JOINT_WAIST]));
    part[TO_HEAD] = vec3_norm(vec3_sub(j[JOINT_HEAD], j[JOINT_NECK]));
    part[PELVIS_LEFT] = body->pelvis.left;
    part[PELVIS_UP] = body->pelvis.up;
    part[CHEST_LEFT] = body->chest.left;
    part[CHEST_UP] = body->chest.up;
    part[HEAD_LEFT] = body->head.left;
    part[HEAD_UP] = body->head.up;
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        const Vec3 wrist = j[JOINT_WRIST + side], ankle = j[JOINT_ANKLE + side];
        part[WRIST + side] = wrist;
        part[ELBOW + side] = bend_of(j[JOINT_SHOULDER + side], j[JOINT_ELBOW + side], wrist,
                                     vec3_scale(body->chest.fwd, -1));
        part[FINGERS + side] = vec3_norm(vec3_sub(j[JOINT_HAND + side], wrist));
        part[ANKLE + side] = ankle;
        part[KNEE + side] =
            bend_of(j[JOINT_HIP + side], j[JOINT_KNEE + side], ankle, body->pelvis.fwd);
        part[BALL + side] = vec3_norm(vec3_sub(j[JOINT_BALL + side], ankle));
        part[TOE + side] = vec3_norm(vec3_sub(j[JOINT_TOE + side], j[JOINT_BALL + side]));
    }
    return pose;
}

/* ankle to ball, ball to toe */
static void foot_lengths(const Skeleton *body, Vec2 out[SIDE_COUNT]) {
    const Vec3 *j = body->joint;
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        out[side] = (Vec2){ vec3_len(vec3_sub(j[JOINT_BALL + side], j[JOINT_ANKLE + side])),
                            vec3_len(vec3_sub(j[JOINT_TOE + side], j[JOINT_BALL + side])) };
    }
}

/* out from the straight line to where the limb bends, as a unit */
static Vec3 bend_of(Vec3 root, Vec3 middle, Vec3 end, Vec3 otherwise) {
    const Vec3 line = vec3_norm(vec3_sub(end, root)), off = vec3_sub(middle, root);
    const Vec3 out = vec3_sub(off, vec3_scale(line, vec3_dot(off, line)));
    return vec3_len(out) > 0.004f ? vec3_norm(out) : otherwise;
}

static Vec3 within(Vec3 root, Vec3 end, float most_m) {
    const Vec3 off = vec3_sub(end, root);
    return vec3_add(root, vec3_scale(off, fminf(1, most_m / fmaxf(vec3_len(off), 1e-6f))));
}

static void build_from(const Rise *rise, const RisePose *pose, Skeleton *out) {
    const BodyBuild *b = &rise->build;
    const Vec3 *part = pose->part;
    Vec3 *j = out->joint;
    out->pelvis = body_axes_from(part[PELVIS_LEFT], part[PELVIS_UP]);
    out->chest = body_axes_from(part[CHEST_LEFT], part[CHEST_UP]);
    out->head = body_axes_from(part[HEAD_LEFT], part[HEAD_UP]);
    j[JOINT_PELVIS] = part[HIPS];
    j[JOINT_WAIST] = along(part[HIPS], part[TO_WAIST], b->to_waist_m);
    j[JOINT_NECK] = along(j[JOINT_WAIST], part[TO_NECK], b->to_neck_m);
    j[JOINT_HEAD] = along(j[JOINT_NECK], part[TO_HEAD], b->to_head_m);
    const LimbLengths arm = { b->upper_arm_m, b->forearm_m }, leg = { b->thigh_m, b->shank_m };
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        const float to_side = side_sign(side);
        const Vec3 shoulder = vec3_add(
            j[JOINT_NECK], body_axes_vector(&out->chest, (Vec3){ 0, to_side * b->half_shoulders_m,
                                                                 b->shoulder_over_neck_m }));
        const Vec3 hip = along(part[HIPS], out->pelvis.left, to_side * b->half_hips_m);
        const Vec3 wrist = within(shoulder, part[WRIST + side], arm.upper_m + arm.lower_m);
        const Vec2 sole_m =
            vec2_lerp(rise->sole_m[0][side], rise->sole_m[1][side], rise_share(rise));
        const Vec3 to_ball = along((Vec3){ 0, 0, 0 }, part[BALL + side], sole_m.x);
        const Vec3 to_toe = along(to_ball, part[TOE + side], sole_m.y);
        Vec3 ankle = part[ANKLE + side]; /* no sole in the ground */
        ankle.z = fmaxf(ankle.z, rise->ground_m - fminf(to_ball.z, to_toe.z));
        ankle = within(hip, ankle, leg.upper_m + leg.lower_m);
        j[JOINT_SHOULDER + side] = shoulder;
        j[JOINT_ELBOW + side] = limb_middle_joint(shoulder, wrist, arm, part[ELBOW + side]);
        j[JOINT_WRIST + side] = wrist;
        j[JOINT_HAND + side] = along(wrist, part[FINGERS + side], b->hand_m);
        j[JOINT_HIP + side] = hip;
        j[JOINT_KNEE + side] = limb_middle_joint(hip, ankle, leg, part[KNEE + side]);
        j[JOINT_ANKLE + side] = ankle;
        j[JOINT_BALL + side] = vec3_add(ankle, to_ball);
        j[JOINT_TOE + side] = vec3_add(ankle, to_toe);
    }
}

static Vec3 along(Vec3 from, Vec3 way, float long_m) {
    return vec3_add(from, vec3_scale(vec3_norm(way), long_m));
}

/* the spine goes `up`, his front `fwd`; bends: the chest is so much farther over to the front */
static void set_trunk(RisePose *pose, Vec3 up, Vec3 fwd, float bends) {
    Vec3 *part = pose->part;
    const Vec3 left = vec3_norm(vec3_cross(up, fwd));
    const Vec3 chest_up = vec3_norm(vec3_add(up, vec3_scale(fwd, bends)));
    part[TO_WAIST] = part[PELVIS_UP] = vec3_norm(up);
    part[TO_NECK] = part[CHEST_UP] = chest_up;
    part[TO_HEAD] = part[HEAD_UP] = chest_up;
    part[PELVIS_LEFT] = part[CHEST_LEFT] = part[HEAD_LEFT] = left;
}

/* under his shoulder, or at the hilt he takes along */
static Vec3 palm_on_ground(const Rise *rise, Vec3 hips, int32_t side) {
    const BodyBuild *b = &rise->build;
    const Vec3 ahead = rise->along, left = { -ahead.y, ahead.x, 0 };
    const float trunk_m = b->to_waist_m + b->to_neck_m, out = side_sign(side);
    Vec3 wrist = vec3_add(hips, vec3_add(vec3_scale(ahead, trunk_m + 0.04f),
                                         vec3_scale(left, 1.15f * out * b->half_shoulders_m)));
    wrist.z = rise->ground_m + PALM_M;
    if (side == SIDE_RIGHT && rise->takes_hilt) {
        const Vec3 shoulder = vec3_add(
            hips, vec3_add(vec3_scale(ahead, trunk_m), vec3_scale(left, -b->half_shoulders_m)));
        wrist = vec3_sub(rise->hilt, vec3_scale(ahead, 0.5f * b->hand_m));
        wrist.z = rise->ground_m + PALM_M;
        wrist = within((Vec3){ shoulder.x, shoulder.y, hips.z + 0.1f }, wrist,
                       ARM_REACHES * (b->upper_arm_m + b->forearm_m));
        wrist.z = fmaxf(wrist.z, rise->ground_m + PALM_M);
    }
    return wrist;
}

static RisePose on_hands_and_knees(const Rise *rise) {
    const BodyBuild *b = &rise->build;
    const Vec3 ahead = rise->along, left = { -ahead.y, ahead.x, 0 }, down = { 0, 0, -1 };
    RisePose pose;
    Vec3 *part = pose.part;
    /* the spine rises a little to the shoulders, his head up: he looks where he is */
    set_trunk(&pose, vec3_norm((Vec3){ ahead.x, ahead.y, 0.22f }), down, 0);
    part[TO_HEAD] = vec3_norm((Vec3){ ahead.x, ahead.y, 0.55f });
    part[HEAD_UP] = vec3_norm((Vec3){ ahead.x, ahead.y, 0.9f });
    part[HIPS] =
        (Vec3){ rise->pelvis.x, rise->pelvis.y, rise->ground_m + KNEE_M + 0.96f * b->thigh_m };
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        const float out = side_sign(side);
        part[WRIST + side] = palm_on_ground(rise, part[HIPS], side);
        part[ELBOW + side] =
            vec3_norm(vec3_add(vec3_scale(ahead, -1), vec3_scale(left, 0.5f * out)));
        part[FINGERS + side] = vec3_norm((Vec3){ ahead.x, ahead.y, -0.15f });
        Vec3 ankle = vec3_add(part[HIPS], vec3_add(vec3_scale(ahead, -0.98f * b->shank_m),
                                                   vec3_scale(left, 1.1f * out * b->half_hips_m)));
        ankle.z = rise->ground_m + 0.97f * rise->sole_m[0][SIDE_LEFT].x;
        part[ANKLE + side] = ankle;
        part[KNEE + side] = vec3_norm((Vec3){ ahead.x, ahead.y, -1 });
        /* on his toes: ready to push */
        part[BALL + side] = vec3_norm((Vec3){ -0.25f * ahead.x, -0.25f * ahead.y, -1 });
        part[TOE + side] = ahead;
    }
    return pose;
}

/* From the back he draws up his knees and rolls over the shoulder that is nearer to the ground. */
static RisePose on_his_side(const Rise *rise, const RisePose *lies, const RisePose *fours) {
    const BodyBuild *b = &rise->build;
    const Vec3 ahead = rise->along, left = { -ahead.y, ahead.x, 0 };
    /* the shoulder that is nearer to the ground */
    const float over = lies->part[CHEST_LEFT].z > 0 ? -1 : 1;
    const Vec3 to_side = vec3_scale(lies->part[CHEST_LEFT], over);
    Vec3 fwd = vec3_sub(to_side, vec3_scale(ahead, vec3_dot(to_side, ahead)));
    fwd.z = 0;
    fwd = vec3_len(fwd) > 0.05f ? vec3_norm(fwd) : left;
    RisePose pose = *fours;
    Vec3 *part = pose.part;
    set_trunk(&pose, vec3_norm((Vec3){ ahead.x, ahead.y, 0.10f }),
              vec3_norm((Vec3){ fwd.x, fwd.y, -0.25f }), 0.45f);
    part[HIPS] = vec3_lerp(rise->pelvis, fours->part[HIPS], 0.25f);
    part[HIPS].z = rise->ground_m + 0.17f;
    const Vec3 chest = vec3_add(part[HIPS], vec3_scale(ahead, b->to_waist_m + 0.7f * b->to_neck_m));
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        const float across = side == SIDE_LEFT ? 0.06f : -0.06f;
        Vec3 wrist = vec3_add(chest, vec3_add(vec3_scale(fwd, 0.30f), vec3_scale(ahead, across)));
        wrist.z = rise->ground_m + PALM_M;
        part[WRIST + side] = vec3_lerp(wrist, fours->part[WRIST + side], 0.3f);
        part[WRIST + side].z = rise->ground_m + PALM_M;
        part[ELBOW + side] = vec3_norm((Vec3){ -fwd.x, -fwd.y, 0.4f });
        part[FINGERS + side] = vec3_norm((Vec3){ fwd.x, fwd.y, -0.2f });
        Vec3 ankle = vec3_add(part[HIPS], vec3_add(vec3_scale(fwd, 0.16f + 0.10f * (float)side),
                                                   vec3_scale(ahead, -0.62f * b->shank_m)));
        ankle.z = rise->ground_m + 0.09f + 0.06f * (float)side;
        part[ANKLE + side] = ankle;
        part[KNEE + side] = vec3_norm(vec3_add(fwd, vec3_scale(ahead, 0.7f)));
        part[BALL + side] = vec3_norm(vec3_sub(vec3_scale(fwd, 0.4f), ahead));
        part[TOE + side] = part[BALL + side];
    }
    return pose;
}

/* The front foot already where it will stand, the other knee on the ground, the left hand on the
 * raised knee, his eyes on where he will face. */
static RisePose on_one_knee(const Rise *rise, const Skeleton *to) {
    const BodyBuild *b = &rise->build;
    const Vec3 *t = to->joint;
    Vec3 fwd = to->pelvis.fwd;
    fwd.z = 0;
    fwd = vec3_norm(fwd);
    const Vec3 left = { -fwd.y, fwd.x, 0 };
    RisePose pose = taken_from(to);
    Vec3 *part = pose.part;
    set_trunk(&pose, vec3_norm((Vec3){ 0.25f * fwd.x, 0.25f * fwd.y, 1 }), fwd, 0.28f);
    part[HEAD_UP] = vec3_norm((Vec3){ 0.1f * fwd.x, 0.1f * fwd.y, 1 });
    const Vec3 middle = vec3_lerp(t[JOINT_ANKLE], t[JOINT_ANKLE + 1], 0.40f);
    part[HIPS] = (Vec3){ middle.x, middle.y, rise->ground_m + 0.60f * b->hip_m };
    /* the hind foot is already on its ball where it will stand, its knee almost down */
    part[ANKLE + SIDE_LEFT] = t[JOINT_ANKLE + SIDE_LEFT];
    part[ANKLE + SIDE_LEFT].z = rise->ground_m + 0.95f * rise->sole_m[0][SIDE_LEFT].x;
    part[BALL + SIDE_LEFT] = vec3_norm((Vec3){ 0.35f * fwd.x, 0.35f * fwd.y, -1 });
    part[KNEE + SIDE_LEFT] = vec3_norm((Vec3){ fwd.x, fwd.y, -0.6f });
    const Vec3 knee = limb_middle_joint(
        vec3_sub(part[HIPS], vec3_scale(left, b->half_hips_m)), part[ANKLE + SIDE_RIGHT],
        (LimbLengths){ b->thigh_m, b->shank_m }, part[KNEE + SIDE_RIGHT]);
    part[WRIST + SIDE_LEFT] = vec3_add(knee, (Vec3){ 0.06f * left.x, 0.06f * left.y, 0.09f });
    part[ELBOW + SIDE_LEFT] = vec3_norm(vec3_add(left, (Vec3){ 0, 0, -0.5f }));
    part[FINGERS + SIDE_LEFT] = vec3_norm((Vec3){ fwd.x, fwd.y, -0.3f });
    /* the sword hand comes up beside him */
    part[WRIST + SIDE_RIGHT] =
        vec3_add(part[HIPS],
                 vec3_add(vec3_scale(left, -0.34f), (Vec3){ 0.16f * fwd.x, 0.16f * fwd.y, 0.10f }));
    part[ELBOW + SIDE_RIGHT] = vec3_norm(vec3_sub((Vec3){ -fwd.x, -fwd.y, 0 }, left));
    return pose;
}
