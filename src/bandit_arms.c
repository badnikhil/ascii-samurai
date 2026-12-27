#include "bandit_parts.h"

#include "hero_hand.h"
#include "hero_shape.h"

#define BLADE_COLS 6
#define BLADE_ROWS 26
#define POINT_ROWS 7
#define POINT_M 0.034f
#define PIPE_COLS 10
#define MOUTH_DEEP_M 0.11f  /* so far one sees into the sheath */
#define MAN_HAND 1.10f      /* times hers, and with his size */
#define SHEATH_GRIP_M 0.05f /* behind its mouth */

typedef struct { /* what a frame carries: ahead along the blade, up out of the edge */
    Vec3 at;
    BodyAxes axes;
} Frame;

static Frame sword_frame(const BanditFigure *f, int32_t side);
static void add_blade(BanditFigure *f, const Frame *frame);
static void add_hilt(BanditFigure *f, const Frame *frame);
static void add_sheath(BanditFigure *f, const Frame *frame, float long_m);
static void add_cord(BanditFigure *f, const Frame *frame);
static void add_table(BanditFigure *f, const NetCut *cut, const Frame *frame,
                      const float (*table)[3]);
static Vec3 on(const Frame *frame, Vec3 at);
static HandPose hand_pose(const BanditFigure *f, int32_t side);
static Vec3 nearest(const Frame *frame, float from_m, float to_m, Vec3 at);

void bandit_swords(BanditFigure *f) {
    const Bandit *man = f->man;
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        if (man->has_sword[side]) {
            const Frame frame = sword_frame(f, side);
            add_blade(f, &frame);
            add_hilt(f, &frame);
        }
    }
    const BodyAxes *hips = &f->pose.axes[TURNS_WITH_PELVIS];
    if (man->kind == BANDIT_THROWER) {
        const Vec3 way =
            vec3_norm(vec3_lerp(man->sheath_prev.to_tip, man->sheath.to_tip, f->alpha));
        const Vec3 left = vec3_cross(hips->up, way);
        const Frame frame = { vec3_lerp(man->sheath_prev.mouth, man->sheath.mouth, f->alpha),
                              body_axes_from(left, vec3_cross(way, left)) };
        add_sheath(f, &frame, BLADE_M + 0.02f);
        add_cord(f, &frame);
    } else if (man->kind == BANDIT_QUICK) { /* two short ones, crossed at the small of his back */
        for (int32_t side = 0; side < SIDE_COUNT; side++) {
            const float out = side_sign(side);
            const Vec3 way =
                vec3_norm(body_axes_vector(hips, (Vec3){ 0.06f * out, -0.86f * out, -0.42f }));
            const Vec3 left = vec3_cross(hips->up, way);
            const Vec3 at = { -0.165f - 0.02f * out, 0.21f * out, 0.20f };
            const Frame frame = { vec3_add(f->pose.joint[JOINT_PELVIS],
                                           body_axes_vector(hips, vec3_scale(at, f->size))),
                                  body_axes_from(left, vec3_cross(way, left)) };
            add_sheath(f, &frame, bandit_blade_m(BANDIT_QUICK) + 0.02f);
        }
    }
}

static Frame sword_frame(const BanditFigure *f, int32_t side) {
    const KatanaPose *a = &f->man->sword_prev[side], *b = &f->man->sword[side];
    return (Frame){ vec3_lerp(a->guard, b->guard, f->alpha),
                    body_axes_from(vec3_lerp(a->axes.left, b->axes.left, f->alpha),
                                   vec3_lerp(a->axes.up, b->axes.up, f->alpha)) };
}

static Vec3 on(const Frame *frame, Vec3 at) {
    return vec3_add(frame->at, body_axes_vector(&frame->axes, at));
}

/* As hers (hero_katana.c): the edge, the ridge on both sides, the back. */
static void add_blade(BanditFigure *f, const Frame *frame) {
    const float long_m = bandit_blade_m(f->man->kind), larger = sqrtf(long_m / BLADE_M);
    const float point_m = POINT_M * larger, straight_m = long_m - point_m;
    Vec3 points[BLADE_ROWS * BLADE_COLS];
    for (int32_t row = 0; row < BLADE_ROWS; row++) {
        const int32_t in_point = row - (BLADE_ROWS - POINT_ROWS);
        const float along_m = in_point < 0
                                  ? straight_m * (float)row / (float)(BLADE_ROWS - POINT_ROWS)
                                  : straight_m + point_m * (float)in_point / (POINT_ROWS - 1);
        const float t = along_m / long_m;
        const float wide_m = lerpf(0.031f, 0.021f, t) * larger;
        const float point = fmaxf(sqrtf(clampf((long_m - along_m) / point_m, 0, 1)), 0.01f);
        const float half_m = 0.5f * lerpf(0.0070f, 0.0050f, t) * larger * point;
        const float back_m = bandit_curve_m(f->man->kind, along_m) - wide_m / 2;
        const float edge_m = back_m + wide_m * point, ridge_m = back_m + 0.32f * wide_m * point;
        const Vec3 across[BLADE_COLS] = {
            { along_m, 0.0002f, edge_m },       { along_m, half_m, ridge_m },
            { along_m, 0.5f * half_m, back_m }, { along_m, -0.5f * half_m, back_m },
            { along_m, -half_m, ridge_m },      { along_m, -0.0002f, edge_m },
        };
        for (int32_t col = 0; col < BLADE_COLS; col++) {
            points[col + row * BLADE_COLS] = on(frame, across[col]);
        }
    }
    bandit_net(f, &(NetCut){ BLADE_ROWS, BLADE_COLS, BANDIT_STEEL, long_m, 0.07f, 0 }, points);
}

/* the wrapped hilt, its cap and the guard */
static void add_hilt(BanditFigure *f, const Frame *frame) {
    const float l = bandit_hilt_m(f->man->kind), w = f->man->kind == BANDIT_HEAVY ? 1.12f : 1;
    /* clang-format off */
    /* along, half its height and its breadth */
    const float hilt[8][3] = {
        { -l,          0.0010f * w, 0.0010f * w }, { -0.985f * l, 0.0160f * w, 0.0115f * w },
        { -0.92f * l,  0.0178f * w, 0.0130f * w }, { -0.70f * l,  0.0164f * w, 0.0120f * w },
        { -0.50f * l,  0.0157f * w, 0.0116f * w }, { -0.25f * l,  0.0164f * w, 0.0122f * w },
        { -0.08f * l,  0.0176f * w, 0.0131f * w }, { -0.004f,     0.0182f * w, 0.0136f * w },
    };
    const float cap[4][3] = {
        { -l - 0.002f, 0.0010f, 0.0010f }, { -l - 0.002f, 0.0182f * w, 0.0135f * w },
        { -l + 0.022f, 0.0192f * w, 0.0144f * w }, { -l + 0.022f, 0.0010f, 0.0010f },
    };
    const float r = 0.0375f * w;
    const float guard[6][3] = {
        { -0.0025f, 0.0010f, 0.0010f }, { -0.0025f, 0.93f * r, 0.88f * r },
        { -0.0035f, r, 0.94f * r },     {  0.0035f, r, 0.94f * r },
        {  0.0025f, 0.93f * r, 0.88f * r }, { 0.0025f, 0.0010f, 0.0010f },
    };
    /* clang-format on */
    add_table(f, &(NetCut){ 8, PIPE_COLS, BANDIT_GRIP, l, 0.095f, 0 }, frame, hilt);
    add_table(f, &(NetCut){ 4, PIPE_COLS, BANDIT_IRON, 0.05f, 0.095f, 0 }, frame, cap);
    add_table(f, &(NetCut){ 6, 20, BANDIT_IRON, 0.08f, 0.22f, 0 }, frame, guard);
}

/* Open at the mouth: over the lip its wall goes on inwards, wide enough for the blade (15.5 mm to
 * edge and back, 3.5 mm to the sides). */
static void add_sheath(BanditFigure *f, const Frame *frame, float long_m) {
    const float l = long_m;
    /* clang-format off */
    const float wood[8][3] = {
        { 0.000f,    0.0172f, 0.0070f }, { 0.000f,    0.0200f, 0.0135f },
        { 0.010f,    0.0202f, 0.0138f }, { 0.016f,    0.0183f, 0.0120f },
        { 0.5f * l,  0.0174f, 0.0110f }, { 0.94f * l, 0.0155f, 0.0100f },
        { 0.985f * l, 0.0140f, 0.0088f }, { l,        0.0010f, 0.0010f },
    };
    const float inside[2][3] = { { MOUTH_DEEP_M, 0.0160f, 0.0058f }, { 0.000f, 0.0172f, 0.0070f } };
    /* clang-format on */
    add_table(f, &(NetCut){ 8, PIPE_COLS, BANDIT_LACQUER, l, 0.095f, 0 }, frame, wood);
    f->part--; /* one thing with the wood */
    add_table(f, &(NetCut){ 2, PIPE_COLS, BANDIT_LINING, MOUTH_DEEP_M, 0.08f, 0 }, frame, inside);
}

/* the cord: wound round the sheath below the mouth, and hanging in a loop */
static void add_cord(BanditFigure *f, const Frame *frame) {
    static const float WOUND[4][3] = { { 0.085f, 0.0150f, 0.0090f },
                                       { 0.087f, 0.0222f, 0.0160f },
                                       { 0.117f, 0.0222f, 0.0160f },
                                       { 0.119f, 0.0150f, 0.0090f } };
    static const Vec3 WAY[6] = { { 0.100f, 0.014f, -0.004f }, { 0.120f, 0.024f, -0.050f },
                                 { 0.180f, 0.026f, -0.095f }, { 0.260f, 0.026f, -0.095f },
                                 { 0.320f, 0.022f, -0.045f }, { 0.335f, 0.008f, 0.010f } };
    enum { ROWS = 16 };
    add_table(f, &(NetCut){ 4, PIPE_COLS, BANDIT_WRAP, 0.05f, 0.12f, 0 }, frame, WOUND);
    Hoop hoops[ROWS];
    for (int32_t row = 0; row < ROWS; row++) {
        hoops[row] = (Hoop){ on(frame, shape_way(WAY, 6, (float)row / (ROWS - 1))),
                             frame->axes.left,
                             { 0.0046f, 0.0046f } };
    }
    bandit_pipe(f, &(NetCut){ ROWS, 6, BANDIT_WRAP, 0.36f, 0.029f, 0 }, hoops);
}

/* rings across the curved middle line, from the first row of the table to the last */
static void add_table(BanditFigure *f, const NetCut *cut, const Frame *frame,
                      const float (*table)[3]) {
    MeshRing rings[HOOPS_MAX];
    Vec3 points[HOOPS_MAX * 20];
    const BanditKind kind = f->man->kind;
    const float way = table[cut->rows - 1][0] > table[0][0] ? 1.0f : -1.0f;
    for (int32_t i = 0; i < cut->rows; i++) {
        const float along_m = table[i][0];
        /* the hilt goes on along the arc, but flatter */
        const float up_m = bandit_curve_m(kind, along_m) * (along_m < 0 ? 0.35f : 1);
        rings[i] = shape_ring((Vec3){ along_m, 0, up_m }, (Vec3){ way, 0, 0 }, (Vec3){ 0, 0, 1 },
                              (Vec2){ table[i][1], table[i][2] });
    }
    mesh_net_round(rings, cut->rows, cut->cols, points);
    for (int32_t i = 0; i < cut->rows * cut->cols; i++) {
        points[i] = on(frame, points[i]);
    }
    bandit_net(f, cut, points);
}

/* Her hand (hero_hand.c), larger. It grows about what it holds, or the hilt would leave the fist.
 */
Vec3 bandit_hand(BanditFigure *f, int32_t side) {
    const HandPose pose = hand_pose(f, side);
    const float held = clampf(pose.grip.weight + pose.other.weight, 0, 1);
    const Vec3 grip = pose.other.weight > pose.grip.weight ? pose.other.at : pose.grip.at;
    const Vec3 fixed = vec3_lerp(pose.wrist, grip, held);
    const float larger = MAN_HAND * f->size * (f->man->kind == BANDIT_HEAVY ? 1.12f : 1);
    for (int32_t nth = 0; nth < HAND_NETS; nth++) {
        HandNet net;
        hero_hand_net(side, &pose, nth, &net);
        for (int32_t i = 0; i < net.cols * net.rows; i++) {
            net.points[i] = vec3_add(fixed, vec3_scale(vec3_sub(net.points[i], fixed), larger));
        }
        const bool is_palm = nth == 0;
        bandit_net(f,
                   &(NetCut){ net.rows, net.cols, BANDIT_SKIN, is_palm ? 0.21f : 0.075f,
                              is_palm ? 0.17f : 0.052f, 0 },
                   net.points);
    }
    const Vec3 wrist = hero_hand_frame(side, &pose).at;
    return vec3_add(fixed, vec3_scale(vec3_sub(wrist, fixed), larger));
}

/* The fist lies on the hilt where the skeleton has it, whatever a finger's breadth it is off. */
static HandPose hand_pose(const BanditFigure *f, int32_t side) {
    const Bandit *man = f->man;
    const Vec3 wrist = f->pose.joint[JOINT_WRIST + side], tip = f->pose.joint[JOINT_HAND + side];
    const Vec3 fist = vec3_lerp(wrist, tip, 0.5f);
    HandPose pose = { .elbow = f->pose.joint[JOINT_ELBOW + side],
                      .wrist = wrist,
                      .tip = tip,
                      .chest = &f->pose.axes[TURNS_WITH_CHEST],
                      .grip = { fist, { 0, 0, 1 }, 0 },
                      .other = { fist, { 0, 0, 1 }, 0 } };
    const int32_t whose = man->has_sword[side] ? side : SIDE_RIGHT;
    if (man->has_sword[whose]) {
        const Frame sword = sword_frame(f, whose);
        const float hilt_m = bandit_hilt_m(man->kind);
        pose.grip = (HandGrip){ nearest(&sword, 0.05f - hilt_m, -0.055f, fist), sword.axes.fwd,
                                man->grip[side], { 0, 0, 0 } };
    }
    if (side == SIDE_LEFT && man->kind == BANDIT_THROWER && man->on_mouth > 0) {
        const Vec3 way = vec3_norm(man->sheath.to_tip);
        pose.other =
            (HandGrip){ vec3_add(vec3_lerp(man->sheath_prev.mouth, man->sheath.mouth, f->alpha),
                                 vec3_scale(way, SHEATH_GRIP_M)),
                        vec3_scale(way, -1), man->on_mouth, { 0, 0, 0 } };
    }
    return pose;
}

static Vec3 nearest(const Frame *frame, float from_m, float to_m, Vec3 at) {
    const float along_m = vec3_dot(vec3_sub(at, frame->at), frame->axes.fwd);
    return on(frame, (Vec3){ clampf(along_m, from_m, to_m), 0, 0 });
}
