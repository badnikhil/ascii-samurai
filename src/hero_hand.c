#include "hero_hand.h"

#include <assert.h>

#include "hero_body.h"
#include "hero_mesh.h"
#include "hero_shape.h"
#include "rotation.h"

#define PALM_COLS 14
#define ARM_ROWS 2 /* of the forearm: farther in, a bent elbow would push it out of the sleeve */
#define PALM_ROWS (ARM_ROWS + 14)
#define FINGER_COLS 8
#define FINGER_ROWS 9
#define FINGERS 4 /* without the thumb */

/* In the hand: along it from the wrist, towards the thumb, out of the palm. A woman's hand of
 * 178 mm (0.108 of the stature) and 75 mm broad; the means of 2208 women are 180.5 and 79.4 (US
 * Army survey of 1988). How long palm and fingers are is a share of that by eye. */
/* clang-format off */
/* along, half its breadth and thickness, the middle towards the thumb and the palm */
static const float PALM[][5] = {
    { -0.120f, 0.0100f, 0.0100f, 0,       0       }, /* thin: it ends unseen in the sleeve */
    { -0.100f, 0.0255f, 0.0225f, 0,       0       },
    { -0.080f, 0.0250f, 0.0215f, 0,       0       },
    { -0.045f, 0.0235f, 0.0195f, 0,       0       },
    { -0.012f, 0.0225f, 0.0160f, 0,       0       },
    {  0.004f, 0.0230f, 0.0148f, 0,       0       },
    {  0.020f, 0.0285f, 0.0150f, 0.0020f, 0.0015f },
    {  0.040f, 0.0335f, 0.0142f, 0.0030f, 0.0015f },
    {  0.060f, 0.0360f, 0.0125f, 0.0010f, 0.0005f },
    {  0.078f, 0.0365f, 0.0108f, 0,       0       },
    {  0.088f, 0.0340f, 0.0080f, 0,      -0.0005f },
    {  0.093f, 0.0280f, 0.0010f, 0,      -0.0010f },
};
/* clang-format on */
typedef struct {
    Vec2 root; /* along, towards the thumb */
    float long_m, radius_m;
    float spread;  /* degrees towards the thumb */
    float open[3]; /* degrees that each joint bends: the hand at rest */
    float closed[3];
} Finger;
static const Finger FINGER[FINGERS] = {
    { { 0.081f, 0.0265f }, 0.071f, 0.0084f, 2, { 22, 33, 16 }, { 52, 84, 50 } },
    { { 0.085f, 0.0085f }, 0.078f, 0.0086f, 0, { 31, 40, 21 }, { 54, 86, 50 } },
    { { 0.082f, -0.0095f }, 0.072f, 0.0082f, -1, { 38, 45, 24 }, { 56, 86, 50 } },
    { { 0.075f, -0.0262f }, 0.057f, 0.0073f, -3, { 44, 48, 26 }, { 58, 84, 48 } },
};
static const float BONE_SHARE[3] = { 0.46f, 0.30f, 0.24f }; /* of a finger */
/* the thumb from its root in the ball of the hand, at rest and closed over the fingers */
static const Vec3 THUMB_OPEN[4] = {
    { 0.012f, 0.018f, 0.004f },
    { 0.040f, 0.036f, 0.013f },
    { 0.066f, 0.043f, 0.020f },
    { 0.090f, 0.042f, 0.026f },
};
static const Vec3 THUMB_CLOSED[4] = {
    { 0.012f, 0.018f, 0.006f },
    { 0.036f, 0.037f, 0.022f },
    { 0.058f, 0.031f, 0.044f },
    { 0.064f, 0.010f, 0.055f },
};
#define SINEWS 1.5f
/* from here on a wrist gives no more, and the hand slips round the handle instead */
#define WRIST_GIVES_RAD 1.1f
#define WRIST_MOST_RAD 1.9f
/* taste: a loose hand curls and lets go, the little finger first, the thumb with them */
#define CURLS_EVERY_S 5.2f
#define CURLS 0.95f
#define FINGER_LATER_S 0.16f
#define THUMB_SHIFTS 0.45f
#define CUPPED 0.42f /* of a fist: fingers up round what lies in the hand */
#define THUMB_RADIUS_M 0.0098f
/* the middle of what a closed hand holds */
#define GRIP_AHEAD_M 0.070f
#define GRIP_OFF_PALM_M 0.030f
#define CLOSES_FROM 0.86f /* of the way to it the fingers begin to close */
#define CLOSES_LATER 0.035f /* and the next finger after it, from the little one to the thumb */
#define STANDS_OFF_M 0.030f /* the open palm, before it closes: the handle is not in it yet */
#define STRETCHES 0.65f /* on the way there her fingers unbend by so much */
/* From hanging to the hilt her right hand turns by 90 to 200 degrees clockwise. */
#define RIGHT_TURNS_MOST_RAD (0.5f * PI_F)

static void finger_points(const Finger *finger, float out, float closed, Vec3 *points);
static Finger finger_laid(int32_t nth, const HandPose *pose, const BodyAxes *hand);
static void palm_points(float out, Vec3 *points, float *shares);
static void digit_points(int32_t side, const HandPose *pose, const BodyAxes *hand, int32_t nth,
                         Vec3 *points);
static FormFrame arm_frame(const FormFrame *hand, const HandPose *pose);
static void thumb_points(float out, float closed, Vec3 *points);
static float closed_by(float held, int32_t nth);
static float curled(const HandPose *pose, int32_t nth);
static FormFrame gripping_frame(int32_t side, const HandPose *pose);
static FormFrame open_frame(int32_t side, const HandPose *pose);
static FormFrame closed_frame(int32_t side, const HandPose *pose, const HandGrip *grip);
static FormFrame turned_between(const FormFrame *from, const FormFrame *to, float share,
                                float most_rad);
static BodyAxes hand_axes(Vec3 fingers, Vec3 thumb, int32_t side);

void hero_hand_cut(int32_t side) {
    const float out = side_sign(side);
    Vec3 points[PALM_ROWS * PALM_COLS];
    float shares[PALM_ROWS * PALM_COLS];
    palm_points(out, points, shares);
    const FormCut palm = { PALM_COLS, PALM_ROWS, true, STUFF_SKIN };
    form_cut(&palm, points);
    form_set_shares(shares);
    const FormCut finger = { FINGER_COLS, FINGER_ROWS, true, STUFF_SKIN };
    for (int32_t i = 0; i < FINGERS; i++) {
        finger_points(&FINGER[i], out, 0, points);
        form_cut(&finger, points);
    }
    thumb_points(out, 0, points);
    form_cut(&finger, points);
}

/* `shares`: how far each point goes with the forearm */
static void palm_points(float out, Vec3 *points, float *shares) {
    MeshRing rings[PALM_ROWS];
    const float from_m = PALM[ARM_ROWS][0], to_m = PALM[SHAPE_COUNT(PALM) - 1][0];
    for (int32_t row = 0; row < PALM_ROWS; row++) {
        const float along_m =
            row < ARM_ROWS
                ? PALM[row][0]
                : lerpf(from_m, to_m, (float)(row - ARM_ROWS) / (PALM_ROWS - ARM_ROWS - 1));
        float m[4];
        shape_measure(PALM[0], SHAPE_COUNT(PALM), 5, along_m, m);
        rings[row] = shape_ring((Vec3){ along_m, m[2] * out, m[3] }, (Vec3){ 1, 0, 0 },
                                (Vec3){ 0, 1, 0 }, (Vec2){ m[0], m[1] });
        for (int32_t col = 0; col < PALM_COLS; col++) {
            shares[col + row * PALM_COLS] = shape_smooth(0.012f, -0.022f, along_m);
        }
    }
    mesh_net_round(rings, PALM_ROWS, PALM_COLS, points);
}

void hero_hand_put(FormFitting *fit, int32_t side, const HandPose *pose) {
    const FormFrame hand = hero_hand_frame(side, pose), arm = arm_frame(&hand, pose);
    form_put_between(fit, &hand, &arm);
    Vec3 points[FINGER_ROWS * FINGER_COLS];
    for (int32_t i = 0; i <= FINGERS; i++) {
        digit_points(side, pose, &hand.axes, i, points);
        for (int32_t k = 0; k < FINGER_ROWS * FINGER_COLS; k++) {
            points[k] = form_frame_point(&hand, points[k]);
        }
        form_put_points(fit, points);
    }
}

void hero_hand_net(int32_t side, const HandPose *pose, int32_t nth, HandNet *out) {
    assert(PALM_ROWS * PALM_COLS <= HAND_NET_POINTS);
    const FormFrame hand = hero_hand_frame(side, pose), arm = arm_frame(&hand, pose);
    float shares[PALM_ROWS * PALM_COLS] = { 0 };
    const bool is_palm = nth == 0;
    out->cols = is_palm ? PALM_COLS : FINGER_COLS;
    out->rows = is_palm ? PALM_ROWS : FINGER_ROWS;
    if (is_palm) {
        palm_points(side_sign(side), out->points, shares);
    } else {
        digit_points(side, pose, &hand.axes, nth - 1, out->points);
    }
    for (int32_t i = 0; i < out->cols * out->rows; i++) {
        out->points[i] = vec3_lerp(form_frame_point(&hand, out->points[i]),
                                   form_frame_point(&arm, out->points[i]), shares[i]);
    }
}

/* a finger, or the thumb after the last of them, in the frame of the hand */
static void digit_points(int32_t side, const HandPose *pose, const BodyAxes *hand, int32_t nth,
                         Vec3 *points) {
    const float out = side_sign(side), free = 1 - pose->laid.weight;
    const float held = fmaxf(pose->grip.weight, pose->other.weight) * free;
    const float closed = closed_by(held, nth);
    if (nth < FINGERS) {
        Finger finger = finger_laid(nth, pose, hand);
        const float stretched = STRETCHES * shape_smooth(0.1f, 0.6f, held);
        for (int32_t i = 0; i < 3; i++) {
            finger.open[i] *= 1 - stretched;
        }
        finger_points(&finger, out, closed, points);
    } else {
        const float shifts = THUMB_SHIFTS * curled(pose, nth) * (1 - pose->laid.weight);
        thumb_points(out, fmaxf(fmaxf(closed, shifts), 0.9f * pose->laid.two), points);
    }
}

/* She takes a thing in this order: the hand is there, then it closes; and lets go the other way. */
static float closed_by(float held, int32_t nth) {
    return shape_smooth(CLOSES_FROM, 1, held + CLOSES_LATER * (float)(nth < FINGERS ? nth : 0));
}

/* 0 at rest .. 1 curled; no two times are the same length */
static float curled(const HandPose *pose, int32_t nth) {
    if (pose->lives_s <= 0) {
        return 0;
    }
    const float t = pose->lives_s + FINGER_LATER_S * (float)nth, turn = TAU_F * t / CURLS_EVERY_S;
    return shape_smooth(-0.3f, 1.2f, sinf(turn + 0.8f * sinf(0.61f * turn)));
}

/* the end of the forearm goes from the elbow to where the hand is */
static FormFrame arm_frame(const FormFrame *hand, const HandPose *pose) {
    const Vec3 along = vec3_norm(vec3_sub(hand->at, pose->elbow));
    const Vec3 turn = vec3_cross(hand->axes.fwd, along);
    const float bent = acosf(clampf(vec3_dot(hand->axes.fwd, along), -1, 1));
    const Vec3 back = vec3_scale(turn, bent / fmaxf(vec3_len(turn), 1e-6f));
    return (FormFrame){ hand->at,
                        body_axes_from(rotation_apply(back, hand->axes.left),
                                       rotation_apply(back, hand->axes.up)),
                        { 0, 0, 0 } };
}

/* The sinews of the fingers run over the wrist: a loose hand bent back curls them, one that hangs
 * opens them. On her thigh they are nearly flat. Two of them out hold a blade as thick as a nail
 * is wide between their middle bones; before that they are a hand's gap apart. The others shut. */
static Finger finger_laid(int32_t nth, const HandPose *pose, const BodyAxes *hand) {
    static const float FLAT[3] = { 9, 19, 11 }, OUT[3] = { 1, 5, 3 };
    static const float APART[2] = { 11, -8 }, NIPS[2] = { 2.2f, -0.9f };
    const HandLaid *laid = &pose->laid;
    const float bent_back = vec3_dot(vec3_norm(vec3_sub(pose->wrist, pose->elbow)), hand->up);
    const float curls = clampf(1 + SINEWS * bent_back, 0.4f, 1.35f) + CURLS * curled(pose, nth);
    Finger finger = FINGER[nth];
    for (int32_t i = 0; i < 3; i++) {
        finger.open[i] = lerpf(finger.open[i] * curls, FLAT[i], laid->weight);
        finger.open[i] = lerpf(finger.open[i], nth < 2 ? OUT[i] : FINGER[nth].closed[i], laid->two);
        finger.open[i] = lerpf(finger.open[i], FINGER[nth].closed[i], CUPPED * laid->cups);
    }
    if (nth < 2) {
        finger.spread = lerpf(finger.spread, lerpf(APART[nth], NIPS[nth], laid->nips), laid->two);
    }
    return finger;
}

/* Rings along three bones, one at each joint and between them, and a round tip. */
static void finger_points(const Finger *finger, float out, float closed, Vec3 *points) {
    static const float RING_ALONG[FINGER_ROWS] = { 0, 0.5f, 1, 1.5f, 2, 2.45f, 2.75f, 2.94f, 3 };
    static const float RING_WIDE[FINGER_ROWS] = { 1.02f, 1,     1.02f, 0.93f, 0.95f,
                                                  0.88f, 0.76f, 0.45f, 0.02f };
    const float spread = finger->spread * SHAPE_RAD * out * (1 - closed);
    const Vec3 ahead = { cosf(spread), sinf(spread), 0 }, side = { -sinf(spread), cosf(spread), 0 };
    Vec3 joint[4] = { { finger->root.x, finger->root.y * out, 0 } }, bone[3];
    float bent = 0;
    for (int32_t i = 0; i < 3; i++) {
        bent += lerpf(finger->open[i], finger->closed[i], closed) * SHAPE_RAD;
        bone[i] = vec3_add(vec3_scale(ahead, cosf(bent)), (Vec3){ 0, 0, sinf(bent) });
        joint[i + 1] = vec3_add(joint[i], vec3_scale(bone[i], finger->long_m * BONE_SHARE[i]));
    }
    MeshRing rings[FINGER_ROWS];
    for (int32_t row = 0; row < FINGER_ROWS; row++) {
        const float at = RING_ALONG[row];
        const int32_t i = at >= 3 ? 2 : (int32_t)at;
        const bool on_joint = at == (float)i && i > 0;
        const Vec3 along = on_joint ? vec3_add(bone[i - 1], bone[i]) : bone[i];
        const float radius_m = finger->radius_m * RING_WIDE[row];
        rings[row] = shape_ring(vec3_lerp(joint[i], joint[i + 1], at - (float)i), along, side,
                                (Vec2){ radius_m, 0.92f * radius_m });
    }
    mesh_net_round(rings, FINGER_ROWS, FINGER_COLS, points);
}

static void thumb_points(float out, float closed, Vec3 *points) {
    static const float RING_WIDE[FINGER_ROWS] = { 1.25f, 1.25f, 1.12f, 1,    0.98f,
                                                  0.98f, 0.85f, 0.55f, 0.02f };
    static const float RING_AT[FINGER_ROWS] = { 0,     0.16f, 0.32f, 0.48f, 0.64f,
                                                0.80f, 0.91f, 0.98f, 1 };
    Vec3 way[4];
    for (int32_t i = 0; i < 4; i++) {
        way[i] = vec3_lerp(THUMB_OPEN[i], THUMB_CLOSED[i], closed);
        way[i].y *= out;
    }
    MeshRing rings[FINGER_ROWS];
    for (int32_t row = 0; row < FINGER_ROWS; row++) {
        const float t = RING_AT[row], radius_m = THUMB_RADIUS_M * RING_WIDE[row];
        const Vec3 along = vec3_sub(shape_way(way, 4, fminf(t + 0.05f, 1)),
                                    shape_way(way, 4, fmaxf(t - 0.05f, 0)));
        rings[row] = shape_ring(shape_way(way, 4, t), along, (Vec3){ -0.5f, 0.6f * out, 0.6f },
                                (Vec2){ radius_m, 0.85f * radius_m });
    }
    mesh_net_round(rings, FINGER_ROWS, FINGER_COLS, points);
}

/* A hand that is laid somewhere stays there as far as `laid` says, whatever else it is at. */
FormFrame hero_hand_frame(int32_t side, const HandPose *pose) {
    const FormFrame frame = gripping_frame(side, pose);
    if (pose->laid.weight <= 0) {
        return frame;
    }
    const FormFrame laid = { pose->wrist, pose->laid.axes, { 0, 0, 0 } };
    return turned_between(&frame, &laid, pose->laid.weight, PI_F);
}

static FormFrame gripping_frame(int32_t side, const HandPose *pose) {
    const float on_grip = clampf(pose->grip.weight, 0, 1);
    const float on_other = clampf(pose->other.weight, 0, 1);
    const float held = fminf(on_grip + on_other, 1);
    const FormFrame open = open_frame(side, pose);
    if (held == 0) {
        return open;
    }
    const FormFrame on = closed_frame(side, pose, &pose->grip);
    const FormFrame there = closed_frame(side, pose, &pose->other);
    FormFrame closed = turned_between(&on, &there, on_other / (on_grip + on_other), PI_F);
    const float off_m = STANDS_OFF_M * (1 - closed_by(held, 0));
    closed.at = vec3_sub(closed.at, vec3_scale(closed.axes.up, off_m));
    return turned_between(&open, &closed, held, side == SIDE_LEFT ? PI_F : RIGHT_TURNS_MOST_RAD);
}

/* First the fingers go the short way, then the hand turns about them as a forearm does: up to
 * `most_rad` counter-clockwise and the rest of a whole turn the other way. The short way there too
 * would flip where it is half a turn. */
static FormFrame turned_between(const FormFrame *from, const FormFrame *to, float share,
                                float most_rad) {
    const Vec3 across = vec3_cross(from->axes.fwd, to->axes.fwd);
    const float sine = vec3_len(across);
    const float swing_rad = atan2f(sine, vec3_dot(from->axes.fwd, to->axes.fwd));
    const Vec3 swing = vec3_scale(across, swing_rad / fmaxf(sine, 1e-6f));
    const Vec3 left = rotation_apply(swing, from->axes.left);
    float turn_rad = atan2f(vec3_dot(vec3_cross(left, to->axes.left), to->axes.fwd),
                            vec3_dot(left, to->axes.left));
    turn_rad -= turn_rad > most_rad ? TAU_F : 0;
    const Vec3 part = vec3_scale(swing, share), fwd = rotation_apply(part, from->axes.fwd);
    const Vec3 turn = vec3_scale(fwd, share * turn_rad);
    const Vec3 up = rotation_apply(turn, rotation_apply(part, from->axes.up));
    return (FormFrame){ vec3_lerp(from->at, to->at, share),
                        body_axes_from(vec3_cross(up, fwd), up),
                        { 0, 0, 0 } };
}

/* At rest the palm looks at her thigh and the thumb ahead; with the forearm raised the thumb is
 * up. */
static FormFrame open_frame(int32_t side, const HandPose *pose) {
    const Vec3 fingers = vec3_norm(vec3_sub(pose->tip, pose->wrist));
    const BodyAxes *chest = pose->chest;
    const Vec3 thumb = vec3_add(vec3_scale(chest->fwd, -vec3_dot(fingers, chest->up)),
                                vec3_scale(chest->up, vec3_dot(fingers, chest->fwd)));
    /* turned in a little, as an arm that hangs loose is */
    const Vec3 in = vec3_scale(chest->left, -0.35f * side_sign(side));
    return (FormFrame){ pose->wrist, hand_axes(fingers, vec3_add(thumb, in), side), { 0, 0, 0 } };
}

/* The handle lies across the palm: the hand is turned about it until it goes on from the forearm,
 * or lies as she took it, and then moved until it holds the middle. */
static FormFrame closed_frame(int32_t side, const HandPose *pose, const HandGrip *grip) {
    const Vec3 arm = vec3_norm(vec3_sub(grip->at, vec3_lerp(pose->elbow, pose->wrist, 0.3f)));
    const bool is_taken = vec3_dot(grip->across, grip->across) > 0;
    const float bent = acosf(clampf(vec3_dot(arm, grip->across), -1, 1));
    const float slips = is_taken ? shape_smooth(WRIST_GIVES_RAD, WRIST_MOST_RAD, bent) : 1;
    const Vec3 way = vec3_lerp(grip->across, arm, slips);
    const Vec3 across = vec3_norm(vec3_sub(way, vec3_scale(grip->way, vec3_dot(way, grip->way))));
    const BodyAxes flat = hand_axes(across, grip->way, side);
    const float far_m = sqrtf(GRIP_AHEAD_M * GRIP_AHEAD_M + GRIP_OFF_PALM_M * GRIP_OFF_PALM_M);
    const float c = GRIP_AHEAD_M / far_m, s = GRIP_OFF_PALM_M / far_m;
    const Vec3 fingers = vec3_sub(vec3_scale(flat.fwd, c), vec3_scale(flat.up, s));
    const Vec3 palm = vec3_add(vec3_scale(flat.up, c), vec3_scale(flat.fwd, s));
    const BodyAxes axes = { fingers, flat.left, palm };
    const Vec3 held = { GRIP_AHEAD_M, 0, GRIP_OFF_PALM_M };
    return (FormFrame){ vec3_sub(grip->at, body_axes_vector(&axes, held)), axes, { 0, 0, 0 } };
}

/* fwd along the fingers and up out of the palm; the thumb is on the left of a left hand seen so, on
 * the right of a right one */
static BodyAxes hand_axes(Vec3 fingers, Vec3 thumb, int32_t side) {
    const Vec3 left = vec3_scale(thumb, side_sign(side));
    const Vec3 square = vec3_sub(left, vec3_scale(fingers, vec3_dot(left, fingers)));
    return body_axes_from(square, vec3_cross(fingers, square));
}
