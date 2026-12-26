#include "hero_foot.h"

#include "hero_mesh.h"
#include "hero_shape.h"

#define LIES_UP_Z 0.6f /* of her pelvis: more, and she is upright */
#define FOOT_COLS 12
#define FOOT_ROWS 14
#define SOLE_COLS 8
#define SOLE_ROWS 12
#define LEG_COLS 12
#define LEG_ROWS 10
#define SHAFT_ROWS 6
#define THONG_COLS 6
#define THONG_ROWS 7

#define KNEE_UP_M (HIP_HEIGHT_M - THIGH_M)
#define SHAFT_TOP_M 0.135f /* a sock ends a hand's breadth over the ankle */

/* clang-format off */
/* Of a foot of 0.152 of the stature, 251 mm; ahead of the ankle joint, half its breadth and height,
 * its middle over the ground; it stands on a sole of 14 mm */
static const float FOOT[][4] = {
    { -0.0510f, 0.0020f, 0.0020f, 0.0340f }, { -0.0460f, 0.0190f, 0.0170f, 0.0350f },
    { -0.0250f, 0.0270f, 0.0280f, 0.0430f }, {  0.0100f, 0.0280f, 0.0340f, 0.0490f },
    {  0.0450f, 0.0300f, 0.0300f, 0.0445f }, {  0.0850f, 0.0360f, 0.0225f, 0.0370f },
    {  0.1250f, 0.0405f, 0.0175f, 0.0320f }, {  0.1600f, 0.0380f, 0.0140f, 0.0285f },
    {  0.1850f, 0.0300f, 0.0110f, 0.0260f }, {  0.1970f, 0.0150f, 0.0075f, 0.0240f },
    {  0.2010f, 0.0020f, 0.0020f, 0.0230f },
};
/* the sandal: ahead, half its breadth */
static const float SOLE[][2] = {
    { -0.0600f, 0.0040f }, { -0.0540f, 0.0250f }, { -0.0300f, 0.0340f }, { 0.0300f, 0.0350f },
    {  0.1000f, 0.0410f }, {  0.1500f, 0.0440f }, {  0.1900f, 0.0360f }, { 0.2050f, 0.0200f },
    {  0.2100f, 0.0030f },
};
/* her leg: over the ground, half its breadth, and how far it goes forward and back */
static const float LEG[][4] = {
    { 0.8000f, 0.0640f, 0.0660f, 0.0680f }, { 0.7000f, 0.0640f, 0.0660f, 0.0640f },
    { 0.6000f, 0.0550f, 0.0580f, 0.0540f }, { 0.5100f, 0.0470f, 0.0510f, 0.0460f },
    { 0.4600f, 0.0450f, 0.0490f, 0.0430f }, { 0.4000f, 0.0430f, 0.0410f, 0.0510f },
    { 0.3300f, 0.0440f, 0.0380f, 0.0570f }, { 0.2500f, 0.0380f, 0.0340f, 0.0480f },
    { 0.1700f, 0.0310f, 0.0310f, 0.0340f }, { 0.1100f, 0.0290f, 0.0310f, 0.0310f },
    { 0.0500f, 0.0180f, 0.0230f, 0.0200f },
};
/* clang-format on */
#define SOLE_THICK_M 0.014f
/* the two straps of a sandal: from between the toes to its side */
static const Vec3 THONG[4] = {
    { 0.158f, 0, 0.0385f },
    { 0.125f, 0.013f, 0.0520f },
    { 0.085f, 0.030f, 0.0480f },
    { 0.045f, 0.034f, 0.0160f },
};

/* the parts of a foot; `in`: 1 or -1, the side of the big toe */
static void cut_sock(float in);
static void cut_sole(float in);
static void cut_thong(float in);
static void cut_foot(const Vec3 *middles, const Vec2 *halves, int32_t rows, int32_t cols,
                     const FormCut *cut);
static void share_with_toes(int32_t cols, int32_t rows, const Vec3 *middles);
static BodyAxes axes_on_bone(Vec3 bone_up, Vec3 left);
static void cut_leg(float from_m, float to_m, float more_m, int32_t rows, uint8_t stuff);

void hero_foot_cut(int32_t side) {
    const float in = -side_sign(side); /* the big toe is there */
    cut_leg(LEG[0][0], 0.115f, 0, LEG_ROWS, STUFF_LEGGINGS);
    cut_leg(SHAFT_TOP_M, 0.050f, 0.003f, SHAFT_ROWS, STUFF_TABI);
    cut_sock(in);
    cut_sole(in);
    cut_thong(in);
}

static void cut_sock(float in) {
    Vec3 middles[FOOT_ROWS];
    Vec2 halves[FOOT_ROWS];
    for (int32_t row = 0; row < FOOT_ROWS; row++) {
        const float t = 0.5f - 0.5f * cosf(PI_F * (float)row / (FOOT_ROWS - 1));
        const float ahead_m = lerpf(FOOT[0][0], FOOT[SHAPE_COUNT(FOOT) - 1][0], t);
        float m[3];
        shape_measure(FOOT[0], SHAPE_COUNT(FOOT), 4, ahead_m, m);
        middles[row] = (Vec3){ ahead_m, in * 0.008f * shape_smooth(0.10f, 0.2f, ahead_m), m[2] };
        halves[row] = (Vec2){ m[0], m[1] };
    }
    cut_foot(middles, halves, FOOT_ROWS, FOOT_COLS,
             &(FormCut){ FOOT_COLS, FOOT_ROWS, true, STUFF_TABI });
    share_with_toes(FOOT_COLS, FOOT_ROWS, middles);
}

static void cut_sole(float in) {
    Vec3 middles[SOLE_ROWS];
    Vec2 halves[SOLE_ROWS];
    for (int32_t row = 0; row < SOLE_ROWS; row++) {
        const float t = 0.5f - 0.5f * cosf(PI_F * (float)row / (SOLE_ROWS - 1));
        const float ahead_m = lerpf(SOLE[0][0], SOLE[SHAPE_COUNT(SOLE) - 1][0], t);
        shape_measure(SOLE[0], SHAPE_COUNT(SOLE), 2, ahead_m, &halves[row].x);
        halves[row].y = SOLE_THICK_M / 2;
        middles[row] = (Vec3){ ahead_m, in * 0.006f * shape_smooth(0.10f, 0.2f, ahead_m),
                               SOLE_THICK_M / 2 + 0.001f };
    }
    cut_foot(middles, halves, SOLE_ROWS, SOLE_COLS,
             &(FormCut){ SOLE_COLS, SOLE_ROWS, true, STUFF_SHOE });
    share_with_toes(SOLE_COLS, SOLE_ROWS, middles);
}

static void cut_thong(float in) {
    Vec3 middles[THONG_ROWS];
    Vec2 halves[THONG_ROWS];
    for (int32_t strap = 0; strap < 2; strap++) {
        for (int32_t row = 0; row < THONG_ROWS; row++) {
            middles[row] = shape_way(THONG, 4, (float)row / (THONG_ROWS - 1));
            /* both begin beside the big toe */
            const float to_side = (float)row / (THONG_ROWS - 1);
            middles[row].y = in * 0.012f * (1 - to_side) + (strap ? 1.0f : -1.0f) * middles[row].y;
            halves[row] = (Vec2){ 0.0052f, 0.0035f };
        }
        cut_foot(middles, halves, THONG_ROWS, THONG_COLS,
                 &(FormCut){ THONG_COLS, THONG_ROWS, true, STUFF_SASH });
        share_with_toes(THONG_COLS, THONG_ROWS, middles);
    }
}

/* a pipe through the middles */
static void cut_foot(const Vec3 *middles, const Vec2 *halves, int32_t rows, int32_t cols,
                     const FormCut *cut) {
    MeshRing rings[MESH_RINGS_MAX];
    Vec3 points[MESH_RINGS_MAX * FOOT_COLS];
    for (int32_t row = 0; row < rows; row++) {
        const Vec3 along =
            vec3_sub(middles[row < rows - 1 ? row + 1 : row], middles[row > 0 ? row - 1 : row]);
        rings[row] = shape_ring(middles[row], (Vec3){ along.x, along.y, 0.5f * along.z },
                                (Vec3){ 0, 1, 0 }, halves[row]);
    }
    mesh_net_round(rings, rows, cols, points);
    form_cut(cut, points);
}

/* the foot bends at its ball */
static void share_with_toes(int32_t cols, int32_t rows, const Vec3 *middles) {
    float shares[FORM_POINTS_MAX];
    for (int32_t i = 0; i < cols * rows; i++) {
        shares[i] = shape_smooth(BALL_AHEAD_M - 0.02f, BALL_AHEAD_M + 0.02f, middles[i / cols].x);
    }
    form_set_shares(shares);
}

/* from above downwards; it bends at the knee, or, the sock, at the ankle */
static void cut_leg(float from_m, float to_m, float more_m, int32_t rows, uint8_t stuff) {
    Vec3 points[LEG_ROWS * LEG_COLS];
    float shares[LEG_ROWS * LEG_COLS];
    const bool is_sock = from_m < KNEE_UP_M;
    for (int32_t row = 0; row < rows; row++) {
        const float up_m = lerpf(from_m, to_m, (float)row / (float)(rows - 1));
        float m[3];
        shape_measure(LEG[0], SHAPE_COUNT(LEG), 4, up_m, m);
        for (int32_t col = 0; col < LEG_COLS; col++) {
            const float turn = TAU_F * (float)col / LEG_COLS, ahead = cosf(turn);
            points[col + row * LEG_COLS] = (Vec3){ ahead * (more_m + (ahead > 0 ? m[1] : m[2])),
                                                   sinf(turn) * (more_m + m[0]), up_m };
            shares[col + row * LEG_COLS] =
                is_sock ? shape_smooth(0.10f, 0.05f, up_m)
                        : shape_smooth(KNEE_UP_M + 0.05f, KNEE_UP_M - 0.05f, up_m);
        }
    }
    const FormCut cut = { LEG_COLS, rows, true, stuff };
    form_cut(&cut, points);
    form_set_shares(shares);
}

void hero_foot_hide(FormFitting *fit, Vec3 at) {
    for (int32_t i = 0; i < 6; i++) { /* leg, sock, foot, sole, two straps */
        form_put_nothing(fit, at);
    }
}

void hero_foot_put(FormFitting *fit, int32_t side, const BodyPose *pose) {
    const Vec3 hip = pose->joint[JOINT_HIP + side], knee = pose->joint[JOINT_KNEE + side];
    const Vec3 ankle = pose->joint[JOINT_ANKLE + side], ball = pose->joint[JOINT_BALL + side];
    const Vec3 toes = vec3_norm(vec3_sub(pose->joint[JOINT_TOE + side], ball));
    const Vec3 way = vec3_norm(vec3_sub(ball, ankle));
    /* the toes alone may point straight down for a moment as she pushes off */
    const Vec3 ahead = vec3_add(vec3_add(way, vec3_scale(toes, 0.5f)),
                                vec3_scale(pose->axes[TURNS_WITH_PELVIS].fwd, 0.2f));
    Vec3 left = { -ahead.y, ahead.x, 0 };
    const BodyAxes *hips = &pose->axes[TURNS_WITH_PELVIS];
    /* they trail behind a swimmer, who lies; as she gets up from her seat a foot would flip */
    if (hips->up.z < LIES_UP_Z && vec3_dot(left, hips->left) < 0) {
        left = vec3_scale(left, -1);
    }
    const FormFrame thigh = { hip,
                              axes_on_bone(vec3_sub(hip, knee), left),
                              { 0, 0, HIP_HEIGHT_M } };
    const FormFrame shank = { knee,
                              axes_on_bone(vec3_sub(knee, ankle), left),
                              { 0, 0, KNEE_UP_M } };
    /* the ball lies ahead of the ankle and below it: turned back by that angle the way is level */
    const BodyAxes down =
        axes_on_bone(vec3_scale(way, -1), left); /* its fwd is out of the instep */
    const float far_m = sqrtf(BALL_AHEAD_M * BALL_AHEAD_M + ANKLE_HEIGHT_M * ANKLE_HEIGHT_M);
    const float level = BALL_AHEAD_M / far_m, steep = ANKLE_HEIGHT_M / far_m;
    const Vec3 up = vec3_sub(vec3_scale(down.fwd, level), vec3_scale(way, steep));
    const FormFrame foot = { ankle, axes_on_bone(up, left), { 0, 0, ANKLE_HEIGHT_M } };
    const Vec3 over_toes = axes_on_bone(vec3_scale(toes, -1), left).fwd;
    const FormFrame front = { ball, axes_on_bone(over_toes, left), { BALL_AHEAD_M, 0, 0 } };
    form_put_between(fit, &thigh, &shank);
    form_put_between(fit, &shank, &foot);
    for (int32_t i = 0; i < 4; i++) { /* foot, sole, two straps */
        form_put_between(fit, &foot, &front);
    }
}

/* exactly along the bone, its left as near to `left` as that allows */
static BodyAxes axes_on_bone(Vec3 bone_up, Vec3 left) {
    const Vec3 up = vec3_norm(bone_up);
    const Vec3 square = vec3_norm(vec3_sub(left, vec3_scale(up, vec3_dot(up, left))));
    return (BodyAxes){ vec3_cross(square, up), square, up };
}
