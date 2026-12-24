#include "hero_katana.h"

#include "hero_mesh.h"
#include "hero_shape.h"

#define BLADE_COLS 6
#define BLADE_ROWS 20
#define PIPE_COLS 10
#define PIPE_ROWS 16
#define GUARD_COLS 20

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
    const FormCut gold = { PIPE_COLS, 4, true, STUFF_GUARD, 0.42f, NULL };
    cut_blade();
    cut_guard();
    cut_pipe(HILT, SHAPE_COUNT(HILT),
             &(FormCut){ PIPE_COLS, PIPE_ROWS, true, STUFF_HILT, 0.45f, NULL });
    cut_fitting(-0.022f, 0.018f, 0.0012f, &gold);
    cut_fitting(-0.311f, 0.024f, 0.0012f, &gold);
    /* the sheath */
    cut_pipe(SHEATH, SHAPE_COUNT(SHEATH),
             &(FormCut){ PIPE_COLS, PIPE_ROWS, true, STUFF_SHEATH, 0.65f, NULL });
    cut_fitting(0.700f, 0.031f, 0.0012f, &gold);
    cut_fitting(0.085f, 0.030f, 0.0038f, &(FormCut){ PIPE_COLS, 4, true, STUFF_SASH, 0, NULL });
    cut_cord();
}

void hero_katana_put(FormFitting *fit, const HeroSword *sword, const BodyAxes *pelvis,
                     float alpha) {
    const SwordHold hold = hero_sword_at(sword, alpha);
    const Sheath sheath = hero_sheath_at(sword, alpha);
    const FormFrame held = { hold.base, hold.axes, { 0, 0, 0 } };
    /* the sheath turns with the sword that is laid into it */
    const float flat = clampf(sword->channel[SWORD_SHEATH_TURN], 0, 1);
    const Vec3 edge =
        body_axes_vector(pelvis, (Vec3){ flat * EDGE_FLAT_X, flat * EDGE_FLAT_Y, 1 - flat });
    const Vec3 left = vec3_cross(edge, sheath.to_tip);
    const FormFrame worn = { sheath.mouth,
                             body_axes_from(left, vec3_cross(sheath.to_tip, left)),
                             { 0, 0, 0 } };
    const bool is_in = vec3_len(vec3_sub(hold.base, sheath.mouth)) < IN_SHEATH_M;
    if (is_in) {
        form_put_nothing(fit, hold.base);
    } else {
        form_put(fit, &held);
    }
    for (int32_t i = 0; i < 4; i++) { /* guard, hilt and its two fittings */
        form_put(fit, &held);
    }
    for (int32_t i = 0; i < 4; i++) { /* sheath, its end, the cord round it and hanging */
        form_put(fit, &worn);
    }
}

/* Six lines: the edge, the ridge on one side, the two sides of the back, the other ridge. */
static void cut_blade(void) {
    Vec3 points[BLADE_ROWS * BLADE_COLS];
    for (int32_t row = 0; row < BLADE_ROWS; row++) {
        const float t = (float)row / (BLADE_ROWS - 1);
        const float along_m = t * BLADE_M;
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
    const FormCut cut = { BLADE_COLS, BLADE_ROWS, true, STUFF_BLADE, 0.45f, NULL };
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
    MeshRing rings[6];
    Vec3 points[6 * GUARD_COLS];
    for (int32_t row = 0; row < 6; row++) {
        rings[row] =
            shape_ring((Vec3){ ACROSS[row][0], 0, 0 }, (Vec3){ 1, 0, 0 }, (Vec3){ 0, 0, 1 },
                       (Vec2){ ACROSS[row][1], 0.94f * ACROSS[row][1] });
    }
    mesh_net_round(rings, 6, GUARD_COLS, points);
    const FormCut cut = { GUARD_COLS, 6, true, STUFF_GUARD, 0.42f, NULL };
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
    const FormCut cut = { COLS, ROWS, true, STUFF_SASH, 0, NULL };
    form_cut(&cut, points);
}
