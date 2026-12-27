#include "hero_katana.h"

#include <assert.h>

#include "hero_mesh.h"
#include "hero_shape.h"

#define TIP_RISES 0.10f /* sines: from here on its tip goes up by only a part of her bow */
#define TIP_GIVES 0.15f
#define BLADE_COLS 6
#define BLADE_ROWS 26
#define POINT_ROWS 7
#define PIPE_COLS 10
#define PIPE_ROWS 16
#define GUARD_COLS 20
#define GUARD_ROWS 6
#define FITTING_ROWS 4
#define THROWN_FORMS 5

/* In the frame of the sword: ahead along the blade from the guard, up out of the edge. The
 * blade of 71 cm is curved by 19 mm, 31 mm wide and 7 thick at the guard, 21 and 5 at the point. A
 * maker's list has 32 and 7 mm, 23 mm at the point and 18 mm of curve for one of 72 cm. */
#define CURVE_M 0.019f /* as in hero_sword_draw.c: the edge is on the outside of it */
#define POINT_M 0.034f /* the length of the point */
#define SHEATH_M 0.73f
#define EDGE_FLAT_X 0.48f /* with the sheath laid flat, as in hero_sword_hold.c */
#define EDGE_FLAT_Y 0.87f
/* so near to its sheath the blade is in it */
#define IN_SHEATH_M 0.05f
/* Worn at rest, (forward, left, up) from the pelvis: the guard a fist before her sash, the hilt
 * towards the middle of her, the sheath through the sash and out behind her left hip. */
static const Vec3 REST_MOUTH_M = { 0.125f, 0.107f, 0.250f };
static const Vec3 REST_WAY = { -0.860f, 0.170f, -0.470f };
#define PIPE_ROUND_M 0.021f /* hilt and sheath with their fittings, to keep off */
#define GUARD_MORE_M 0.019f
#define GUARD_NEAR_M 0.025f
#define GUARD_FAR_M 0.08f /* there nothing of the bell is left */
/* cloth that lies over it comes down this far beside it: steeper, it leaps as the sword goes by */
#define DRAPE_M 0.12f

/* her forearm so near to the empty sheath, axis to axis, lies on it ... */
#define ARM_ON_IT_M 0.060f
#define ARM_CLEAR_M 0.110f
#define ARM_LOOKS 8
/* ... which then goes so far back and down */
#define MOUTH_BACK_M 0.20f
#define MOUTH_DOWN_M 0.03f

/* clang-format off */
/* along, half its height and its breadth */
static const float SHEATH[][3] = {
    { -0.001f, 0.0010f, 0.0010f }, {  0.000f, 0.0185f, 0.0125f }, { 0.012f, 0.0190f, 0.0130f },
    {  0.016f, 0.0170f, 0.0112f }, {  0.400f, 0.0165f, 0.0105f }, { 0.700f, 0.0150f, 0.0098f },
    {  0.722f, 0.0130f, 0.0085f }, {  0.730f, 0.0010f, 0.0010f },
};
static const float HILT[][3] = {
    { -0.310f, 0.0010f, 0.0010f }, { -0.306f, 0.0155f, 0.0110f }, { -0.285f, 0.0175f, 0.0128f },
    { -0.160f, 0.0155f, 0.0115f }, { -0.030f, 0.0175f, 0.0130f }, { -0.004f, 0.0180f, 0.0134f },
};
/* clang-format on */

static Vec3 behind_her_arm(const BodyPose *pose, const FormFrame *worn, float on_hilt);
static FormFrame sheath_frame(Vec3 mouth, Vec3 to_tip, Vec3 edge);
static float curve_at(float along_m);
static void cut_blade(void);
static void cut_pipe(const float (*table)[3], int32_t table_rows, const FormCut *cut);
static void cut_guard(void);
static void cut_fitting(float along_m, float long_m, float more_m, const FormCut *cut);
static void cut_cord(void);

/* as an arc through guard and point goes on into the hilt, but flatter there */
static float curve_at(float along_m) {
    const float share = along_m / BLADE_M;
    return CURVE_M * 4 * share * (share < 0 ? 0.35f * (1 - share) : 1 - share);
}

void hero_katana_cut(void) {
    const FormCut gold = { PIPE_COLS, 4, true, STUFF_GUARD };
    hero_katana_cut_thrown();
    /* the sheath */
    cut_pipe(SHEATH, SHAPE_COUNT(SHEATH), &(FormCut){ PIPE_COLS, PIPE_ROWS, true, STUFF_SHEATH });
    cut_fitting(0.700f, 0.031f, 0.0012f, &gold);
    cut_fitting(0.085f, 0.030f, 0.0038f, &(FormCut){ PIPE_COLS, 4, true, STUFF_SASH });
    cut_cord();
}

/* blade, guard, hilt and its two fittings */
void hero_katana_cut_thrown(void) {
    const FormCut gold = { PIPE_COLS, 4, true, STUFF_GUARD };
    cut_blade();
    cut_guard();
    cut_pipe(HILT, SHAPE_COUNT(HILT), &(FormCut){ PIPE_COLS, PIPE_ROWS, true, STUFF_HILT });
    cut_fitting(-0.022f, 0.018f, 0.0012f, &gold);
    cut_fitting(-0.311f, 0.024f, 0.0012f, &gold);
}

void hero_katana_put_thrown(FormFitting *fit, const ThrownKatana *thrown, Vec3 hidden,
                            float alpha) {
    const bool is_there = thrown && thrown->state != KATANA_NOWHERE;
    const KatanaPose pose = is_there ? katana_at(thrown, alpha) : (KatanaPose){ 0 };
    const FormFrame frame = { pose.guard, pose.axes, { 0, 0, 0 } };
    for (int32_t i = 0; i < THROWN_FORMS; i++) {
        if (is_there) {
            form_put(fit, &frame);
        } else {
            form_put_nothing(fit, hidden);
        }
    }
}

KatanaPlace hero_katana_laid(const KatanaPose *laid) {
    const FormFrame frame = { laid->guard, laid->axes, { 0, 0, 0 } };
    return (KatanaPlace){ frame, frame, true };
}

/* The sash is loose: when she bows deep the sheath stays low behind her and does not stand up. */
static Vec3 no_mast(Vec3 to_tip) {
    to_tip.z = fminf(to_tip.z, TIP_RISES + TIP_GIVES * (to_tip.z - TIP_RISES));
    return vec3_norm(to_tip);
}

KatanaPlace hero_katana_at(const HeroSword *sword, const BodyPose *pose, float alpha) {
    const SwordHold hold = hero_sword_at(sword, alpha);
    const Sheath sheath = hero_sheath_at(sword, alpha);
    const BodyAxes *pelvis = &pose->axes[TURNS_WITH_PELVIS];
    const float hands = fmaxf(hero_sword_channel_at(sword, SWORD_RIGHT, alpha),
                              fmaxf(hero_sword_channel_at(sword, SWORD_LEFT, alpha),
                                    hero_sword_channel_at(sword, SWORD_LEFT_MOUTH, alpha)));
    const float rest = 1 - shape_smooth(0, 1, hands);
    const Vec3 rest_at =
        vec3_add(pose->joint[JOINT_PELVIS], body_axes_vector(pelvis, REST_MOUTH_M));
    const Vec3 mouth = vec3_lerp(sheath.mouth, rest_at, rest);
    const Vec3 to_tip = no_mast(
        vec3_norm(vec3_lerp(sheath.to_tip, body_axes_vector(pelvis, vec3_norm(REST_WAY)), rest)));
    /* the sheath turns with the sword that is laid into it */
    const float flat = clampf(hero_sword_channel_at(sword, SWORD_SHEATH_TURN, alpha), 0, 1);
    const Vec3 edge =
        body_axes_vector(pelvis, (Vec3){ flat * EDGE_FLAT_X, flat * EDGE_FLAT_Y, 1 - flat });
    KatanaPlace place = { .held = { hold.base, hold.axes, { 0, 0, 0 } },
                          .worn = sheath_frame(mouth, to_tip, edge),
                          .is_in = vec3_len(vec3_sub(hold.base, sheath.mouth)) < IN_SHEATH_M };
    if (!place.is_in) {
        place.worn.at =
            behind_her_arm(pose, &place.worn, hero_sword_channel_at(sword, SWORD_LEFT, alpha));
    }
    if (place.is_in && rest > 0) {
        place.held.at = vec3_add(mouth, vec3_scale(vec3_sub(hold.base, sheath.mouth), 1 - rest));
        place.held.axes = place.worn.axes;
    }
    return place;
}

/* With both hands on a sword held low her left arm lies across the empty sheath, and its mouth
 * would come out of her sleeve: it is pushed back under her arm. Not for an arm that only swings
 * by. */
static Vec3 behind_her_arm(const BodyPose *pose, const FormFrame *worn, float on_hilt) {
    const Vec3 elbow = pose->joint[JOINT_ELBOW + SIDE_LEFT];
    const Vec3 wrist = pose->joint[JOINT_WRIST + SIDE_LEFT];
    float near_m = 1;
    for (int32_t i = 0; i <= ARM_LOOKS; i++) {
        const Vec3 off = vec3_sub(vec3_lerp(elbow, wrist, (float)i / ARM_LOOKS), worn->at);
        const float along_m = clampf(vec3_dot(off, worn->axes.fwd), 0, SHEATH_M);
        near_m = fminf(near_m, vec3_len(vec3_sub(off, vec3_scale(worn->axes.fwd, along_m))));
    }
    const float share = on_hilt * shape_smooth(ARM_CLEAR_M, ARM_ON_IT_M, near_m);
    return vec3_add(worn->at,
                    vec3_add(vec3_scale(worn->axes.fwd, share * MOUTH_BACK_M),
                             vec3_scale(pose->axes[TURNS_WITH_PELVIS].up, share * -MOUTH_DOWN_M)));
}

KatanaPlace hero_katana_rest(void) {
    const FormFrame worn = sheath_frame(REST_MOUTH_M, vec3_norm(REST_WAY), (Vec3){ 0, 0, 1 });
    return (KatanaPlace){ worn, worn, true };
}

static FormFrame sheath_frame(Vec3 mouth, Vec3 to_tip, Vec3 edge) {
    const Vec3 left = vec3_cross(edge, to_tip);
    return (FormFrame){ mouth, body_axes_from(left, vec3_cross(to_tip, left)), { 0, 0, 0 } };
}

/* Seen along `out` the sword is a line, thick at the guard. */
float hero_katana_clear_m(const KatanaPlace *katana, Vec3 at, Vec3 out, float room_m) {
    const Vec3 way = katana->worn.axes.fwd, off = vec3_sub(at, katana->worn.at);
    const Vec3 seen_way = vec3_sub(way, vec3_scale(out, vec3_dot(way, out)));
    const Vec3 seen_off = vec3_sub(off, vec3_scale(out, vec3_dot(off, out)));
    const float along_m =
        clampf(vec3_dot(seen_off, seen_way) / fmaxf(vec3_dot(seen_way, seen_way), 0.01f),
               katana->is_in ? -HILT_M : 0, SHEATH_M);
    const Vec3 beside = vec3_sub(seen_off, vec3_scale(seen_way, along_m));
    const float beside_m2 = vec3_dot(beside, beside);
    const float ahead_m = along_m * vec3_dot(way, out) - vec3_dot(off, out);
    const float most_m = PIPE_ROUND_M + GUARD_MORE_M + room_m, far_m = 2 * most_m + DRAPE_M;
    /* PERF: nearly all of her cloth is nowhere near it; that saves 0.1 ms a picture */
    if (ahead_m + most_m <= 0 || beside_m2 >= far_m * far_m) {
        return 0;
    }
    const bool by_guard = katana->is_in && fabsf(along_m) < GUARD_FAR_M;
    const float guard_m = by_guard ? GUARD_MORE_M * shape_bell(along_m, GUARD_NEAR_M) : 0;
    const float reach_m = PIPE_ROUND_M + guard_m + room_m;
    return fmaxf(ahead_m + reach_m, 0) *
           shape_smooth(2 * reach_m + DRAPE_M, reach_m, sqrtf(beside_m2));
}

/* PERF: four points at a time; only those by the guard, which is a bell, one by one. */
void hero_katana_clear_all(const KatanaPlace *katana, const Vec3 *at, int32_t count, Vec3 out,
                           float room_m, float *out_way_m) {
    const Vec3 way = katana->worn.axes.fwd, from = katana->worn.at;
    const float way_out = vec3_dot(way, out);
    const Vec3 seen = vec3_sub(way, vec3_scale(out, way_out));
    const float seen2 = vec3_dot(seen, seen), by = 1 / fmaxf(seen2, 0.01f);
    const float first_m = katana->is_in ? -HILT_M : 0;
    const float reach_m = PIPE_ROUND_M + room_m, by_fade = 1 / (reach_m + DRAPE_M);
    const float far_m = 2 * (reach_m + GUARD_MORE_M) + DRAPE_M;
    bool is_by_guard[FORM_POINTS_MAX];
    assert(count <= FORM_POINTS_MAX);
    for (int32_t i = 0; i < count; i++) {
        const float x = at[i].x - from.x, y = at[i].y - from.y, z = at[i].z - from.z;
        const float on_out = x * out.x + y * out.y + z * out.z;
        const float on_way = x * seen.x + y * seen.y + z * seen.z;
        const float free_m = on_way * by, from_first_m = free_m > first_m ? free_m : first_m;
        const float along_m = from_first_m < SHEATH_M ? from_first_m : SHEATH_M;
        const float beside_m2 =
            x * x + y * y + z * z - on_out * on_out + along_m * (along_m * seen2 - 2 * on_way);
        const float beside_m = sqrtf(beside_m2 > 0 ? beside_m2 : 0);
        const float ahead_m = along_m * way_out - on_out + reach_m;
        const float t = (2 * reach_m + DRAPE_M - beside_m) * by_fade;
        const float near = t > 0 ? (t < 1 ? t : 1) : 0;
        out_way_m[i] = (ahead_m > 0 ? ahead_m : 0) * near * near * (3 - 2 * near);
        is_by_guard[i] =
            (fabsf(along_m) < GUARD_FAR_M) & (beside_m < far_m) & (ahead_m + GUARD_MORE_M > 0);
    }
    for (int32_t i = 0; i < count && katana->is_in; i++) {
        if (is_by_guard[i]) {
            out_way_m[i] = hero_katana_clear_m(katana, at[i], out, room_m);
        }
    }
}

void hero_katana_lay_by(const KatanaPlace *katana, Vec3 out, Vec2 room, Vec3 *points,
                        int32_t count) {
    float way_m[FORM_POINTS_MAX];
    hero_katana_clear_all(katana, points, count, out, room.x, way_m);
    for (int32_t i = 0; i < count; i++) {
        points[i] = vec3_add(points[i], vec3_scale(out, 0.9f * fminf(way_m[i], room.y)));
    }
}

Vec3 hero_katana_under(const BodyAxes *hips) {
    return vec3_norm(vec3_sub(vec3_scale(hips->left, -0.5f), hips->up));
}

void hero_katana_put(FormFitting *fit, const KatanaPlace *katana) {
    if (katana->is_in) {
        form_put_nothing(fit, katana->held.at);
    } else {
        form_put(fit, &katana->held);
    }
    for (int32_t i = 0; i < 4; i++) { /* guard, hilt and its two fittings */
        form_put(fit, &katana->held);
    }
    for (int32_t i = 0; i < 4; i++) { /* sheath, its end, the cord round it and hanging */
        form_put(fit, &katana->worn);
    }
}

/* Six lines: the edge, the ridge on one side, the two sides of the back, the other ridge. */
static void cut_blade(void) {
    Vec3 points[BLADE_ROWS * BLADE_COLS];
    for (int32_t row = 0; row < BLADE_ROWS; row++) {
        /* seven rows for the point alone, or it is a chisel */
        const float straight_m = BLADE_M - POINT_M;
        const float along_m =
            row < BLADE_ROWS - POINT_ROWS
                ? straight_m * (float)row / (float)(BLADE_ROWS - POINT_ROWS)
                : straight_m + POINT_M * (float)(row - BLADE_ROWS + POINT_ROWS) / (POINT_ROWS - 1);
        const float t = along_m / BLADE_M;
        const float wide_m = lerpf(0.031f, 0.021f, t), thick_m = lerpf(0.0070f, 0.0050f, t);
        /* at the point the edge runs up to the back */
        const float left_m = clampf((BLADE_M - along_m) / POINT_M, 0, 1);
        const float point = fmaxf(sqrtf(left_m), 0.01f), up_m = curve_at(along_m);
        const float back_m = up_m - wide_m / 2, edge_m = back_m + wide_m * point;
        const float ridge_m = back_m + 0.32f * wide_m * point, half_m = thick_m / 2 * point;
        const Vec3 across[BLADE_COLS] = {
            { along_m, 0.0002f, edge_m },       { along_m, half_m, ridge_m },
            { along_m, 0.5f * half_m, back_m }, { along_m, -0.5f * half_m, back_m },
            { along_m, -half_m, ridge_m },      { along_m, -0.0002f, edge_m },
        };
        for (int32_t col = 0; col < BLADE_COLS; col++) {
            points[col + row * BLADE_COLS] = across[col];
        }
    }
    const FormCut cut = { BLADE_COLS, BLADE_ROWS, true, STUFF_BLADE };
    form_cut(&cut, points);
}

/* closed at both ends: the first and the last row of the table are points */
static void cut_pipe(const float (*table)[3], int32_t table_rows, const FormCut *cut) {
    MeshRing rings[PIPE_ROWS];
    Vec3 points[PIPE_ROWS * PIPE_COLS];
    for (int32_t row = 0; row < cut->rows; row++) {
        /* more rows at the ends */
        const float t = 0.5f - 0.5f * cosf(PI_F * (float)row / (float)(cut->rows - 1));
        const float along_m = lerpf(table[0][0], table[table_rows - 1][0], t);
        Vec2 half_m;
        shape_measure(table[0], table_rows, 3, along_m, &half_m.x);
        rings[row] = shape_ring((Vec3){ along_m, 0, curve_at(along_m) }, (Vec3){ 1, 0, 0 },
                                (Vec3){ 0, 0, 1 }, half_m);
    }
    mesh_net_round(rings, cut->rows, PIPE_COLS, points);
    form_cut(cut, points);
}

static void cut_guard(void) {
    static const float ACROSS[6][2] = {
        /* along, radius */
        { -0.0025f, 0.0010f }, { -0.0025f, 0.0350f }, { -0.0035f, 0.0375f },
        { 0.0035f, 0.0375f },  { 0.0025f, 0.0350f },  { 0.0025f, 0.0010f },
    };
    MeshRing rings[GUARD_ROWS];
    Vec3 points[GUARD_ROWS * GUARD_COLS];
    for (int32_t row = 0; row < 6; row++) {
        rings[row] =
            shape_ring((Vec3){ ACROSS[row][0], 0, 0 }, (Vec3){ 1, 0, 0 }, (Vec3){ 0, 0, 1 },
                       (Vec2){ ACROSS[row][1], 0.94f * ACROSS[row][1] });
    }
    mesh_net_round(rings, 6, GUARD_COLS, points);
    const FormCut cut = { GUARD_COLS, 6, true, STUFF_GUARD };
    form_cut(&cut, points);
}

/* a ring round the hilt or the sheath, that much thicker than it is there */
static void cut_fitting(float along_m, float long_m, float more_m, const FormCut *cut) {
    MeshRing rings[4];
    Vec3 points[4 * PIPE_COLS];
    for (int32_t row = 0; row < 4; row++) {
        const bool is_end = row == 0 || row == 3;
        const float at_m = along_m + (row < 2 ? 0 : long_m);
        const bool on_hilt = along_m < 0;
        Vec2 half_m;
        shape_measure(on_hilt ? HILT[0] : SHEATH[0],
                      on_hilt ? SHAPE_COUNT(HILT) : SHAPE_COUNT(SHEATH), 3,
                      clampf(at_m, -0.300f, 0.715f), &half_m.x);
        half_m =
            is_end ? (Vec2){ 0.0005f, 0.0005f } : (Vec2){ half_m.x + more_m, half_m.y + more_m };
        rings[row] = shape_ring((Vec3){ at_m, 0, curve_at(at_m) }, (Vec3){ 1, 0, 0 },
                                (Vec3){ 0, 0, 1 }, half_m);
    }
    mesh_net_round(rings, 4, PIPE_COLS, points);
    form_cut(cut, points);
}

/* sageo: the cord hangs from the sheath in a loop */
static void cut_cord(void) {
    static const Vec3 WAY[6] = { { 0.100f, 0.012f, -0.004f }, { 0.120f, 0.022f, -0.050f },
                                 { 0.180f, 0.024f, -0.095f }, { 0.260f, 0.024f, -0.095f },
                                 { 0.320f, 0.020f, -0.045f }, { 0.335f, 0.008f, 0.010f } };
    enum { ROWS = 16, COLS = 6 };
    MeshRing rings[ROWS];
    Vec3 points[ROWS * COLS];
    for (int32_t row = 0; row < ROWS; row++) {
        const float t = (float)row / (ROWS - 1);
        const Vec3 along = vec3_sub(shape_way(WAY, 6, fminf(t + 0.03f, 1)),
                                    shape_way(WAY, 6, fmaxf(t - 0.03f, 0)));
        rings[row] =
            shape_ring(shape_way(WAY, 6, t), along, (Vec3){ 0, 1, 0 }, (Vec2){ 0.0042f, 0.0042f });
    }
    mesh_net_round(rings, ROWS, COLS, points);
    const FormCut cut = { COLS, ROWS, true, STUFF_SASH };
    form_cut(&cut, points);
}
