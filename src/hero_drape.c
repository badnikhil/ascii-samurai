#include "hero_drape.h"

#include <string.h>

#include "hash.h"
#include "hero_dress.h"
#include "hero_head.h"
#include "hero_mesh.h"
#include "hero_shape.h"

#define SKIRT_COLS 120 /* 3 degrees each */
#define SKIRT_ROWS 16
#define SKIRT_SHOWN 0.84f   /* of the cloth's length: its hem leaves the feet to be seen */
#define SKIRT_LINING_ROWS 2 /* turned in at the hem */
#define SKIRT_NODE_COLS 12
#define SKIRT_STEPS (SKIRT_COLS / SKIRT_NODE_COLS)
#define SKIRT_ALL_ROWS (SKIRT_ROWS + SKIRT_LINING_ROWS)
#define SLEEVE_COLS 22
#define SLEEVE_ROWS 15
#define SLEEVE_LINING_ROWS 3
#define SLEEVE_ALL_ROWS (SLEEVE_ROWS + SLEEVE_LINING_ROWS)
#define TAIL_COLS 12
#define TAIL_ROWS 22
#define STRAND_COLS 6
#define STRAND_ROWS 16
#define STRANDS 22
#define STRAP_COLS 6
#define STRAP_ROWS 14
#define WAY_MAX 12
#define END_COLS 20 /* of the scarf: ten on each side of the cloth */
#define END_ROWS 26
#define PAST_MOST_M 0.18f

/* clang-format off */
/* The pleats of a hakama: five in front, two behind. Degrees round her from the front, which way
 * the fold lies open: 0 a box in the middle, 1 towards her left, -1 towards her right. */
static const float PLEATS[][3] = {
    { -60, -36, -1 }, { -36, -12, -1 }, { -12, 12, 0 }, { 12, 36, 1 }, { 36, 60, 1 },
    { 150, 180, -1 }, { 180, 210, 1 },
};
/* her hips and seat under it: up from the hip joints, half breadth, front, back */
static const float HIPS[][4] = {
    {  0.170f, 0.1150f, 0.0820f, 0.0760f }, {  0.100f, 0.1400f, 0.0900f, 0.1000f },
    {  0.030f, 0.1620f, 0.0980f, 0.1180f }, { -0.030f, 0.1700f, 0.1000f, 0.1210f },
    { -0.100f, 0.1650f, 0.1000f, 0.1120f }, { -0.200f, 0.1500f, 0.0900f, 0.0850f },
};
/* the ponytail: down it 0..1, its radius */
static const float TAIL_RADIUS[][2] = {
    { 0, 0.0140f }, { 0.08f, 0.0170f }, { 0.25f, 0.0195f }, { 0.45f, 0.0175f }, { 0.7f, 0.0095f },
    { 0.9f, 0.0045f }, { 1, 0.0006f },
};
/* clang-format on */
#define HIPS_DEEP 0.4f /* (share of the way out of them)^2 */
#define PLEAT_WAIST_M 0.0015f
#define PLEAT_HEM_M 0.030f
#define PLEAT_SOFT_M 0.010f /* loose folds at her sides, at the hem */
#define LINING_UP_M 0.030f  /* from row to row */

#define ARM_POINTS 6
#define SLEEVE_IN_HER_M 0.030f /* its radius where it begins, in her trunk; then by her */
#define SLEEVE_BY_SHOULDER_M 0.046f
#define SHOULDER_FALLS_M \
    0.014f /* the seam lies lower than the joint, or it stands up like a puff */
#define SLEEVE_BY_WRIST_M 0.045f
#define LINING_IN_M 0.008f
#define SLEEVE_BAG_M 0.014f     /* half the thickness of the bag at its lower edge */
#define SLEEVE_LONG 0.86f       /* the net of the cloth is taken this far down */
#define SLEEVE_CORNER 0.55f     /* the lower corner at the hand is round: so much is left there */
#define SLEEVE_HANGS_FROM 0.36f /* of the arm: over it the sleeve is a pipe */
#define SLEEVE_ROUND_ARM 0.12f  /* of its height over the arm: that stays by it, the rest hangs */
/* a cut flings the net of the cloth up over her arm; drawn so it stands there like a board */
#define SLEEVE_FLIES_UP 0.3f
#define SLEEVE_FIRM_M 0.10f /* a bag shorter than that does not say where down is */

#define RIBBON_HALF_M 0.013f
#define SASH_HALF_M 0.027f
#define SASH_OFF_HIPS_M 0.022f
#define STRAP_THICK_M 0.0028f
/* how far off the sword cloth is laid, and how far it is moved at most: further tears a sleeve */
static const Vec2 CLOTH_OFF_SWORD_M = { 0.014f, 0.14f }, SASH_OFF_SWORD_M = { 0.030f, 1 };

static float pleat_out[SKIRT_COLS]; /* -1..1: how far each column stands out */
static float soft_out[SKIRT_COLS];
static float turn_cos[SKIRT_COLS], turn_sin[SKIRT_COLS];

static void cut_skirt(void);
static float pleat_at(float turn_deg);
static void set_lined_places(int32_t cols, int32_t rows, int32_t all_rows);
static void cut_pipe(int32_t cols, int32_t rows, uint8_t stuff);
static void put_skirt(FormFitting *fit, const Drape *drape);
static void skirt_surface(const Drape *drape, Vec3 *points);
static Vec3 off_her_hips(const BodyAxes *axes, Vec3 pelvis, Vec3 at, int32_t col);
static Vec3 beside_her_hips(const BodyAxes *axes, Vec3 pelvis, Vec3 at);
static void pleat_skirt(const Vec3 *smooth, Vec3 *points);
static void turn_in_hem(const Vec3 *smooth, Vec3 *points);
static void lay_by_sword(const Drape *drape, Vec3 out, Vec2 room, Vec3 *points, int32_t count);
static Vec3 under_sword(const Drape *drape);
static void put_sleeve(FormFitting *fit, const Drape *drape, int32_t side);
static void put_tail(FormFitting *fit, const Drape *drape);
static void put_strap(FormFitting *fit, const Drape *drape, OutfitPart part);
static void cut_scarf_end(void);
typedef struct { /* what the ends of the scarf pass, on which side and how far from its middle */
    OutfitPart part;
    Vec3 out;
    float room_m;
} Past;
static float way_past_m(const Drape *drape, const Past *past, Vec3 at);
static void put_scarf_end(FormFitting *fit, const Drape *drape, OutfitPart part);
static int32_t way_of(const Drape *drape, OutfitPart part, Vec3 *way);
static void carry_sides(const Vec3 *middles, int32_t count, Vec3 first, Vec3 *alongs, Vec3 *sides);

void hero_drape_cut(void) {
    cut_skirt();
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        Vec3 points[SLEEVE_ALL_ROWS * SLEEVE_COLS];
        for (int32_t i = 0; i < SLEEVE_ALL_ROWS * SLEEVE_COLS; i++) {
            const float turn = TAU_F * (float)(i % SLEEVE_COLS) / SLEEVE_COLS;
            const float down = (float)(i / SLEEVE_COLS) / (SLEEVE_ROWS - 1);
            /* 0.31 m round the arm, 0.56 round the bag */
            const float radius_m = lerpf(0.049f, 0.090f, shape_smooth(0.3f, 0.7f, down));
            points[i] = (Vec3){ radius_m * cosf(turn), radius_m * sinf(turn), -0.60f * down };
        }
        const FormCut cut = { SLEEVE_COLS, SLEEVE_ALL_ROWS, true, STUFF_SLEEVE };
        form_cut(&cut, points);
        set_lined_places(SLEEVE_COLS, SLEEVE_ROWS, SLEEVE_ALL_ROWS);
    }
    cut_pipe(TAIL_COLS, TAIL_ROWS, STUFF_TAIL);
    for (int32_t i = 0; i < STRANDS; i++) {
        cut_pipe(STRAND_COLS, STRAND_ROWS, STUFF_TAIL);
    }
    for (int32_t i = 0; i < 2 * SIDE_COUNT; i++) {
        cut_pipe(STRAP_COLS, STRAP_ROWS, STUFF_SASH);
    }
    for (int32_t i = 0; i < SIDE_COUNT; i++) {
        cut_scarf_end();
    }
}

void hero_drape_put(FormFitting *fit, const Drape *drape) {
    put_skirt(fit, drape);
    put_sleeve(fit, drape, SIDE_LEFT);
    put_sleeve(fit, drape, SIDE_RIGHT);
    put_tail(fit, drape);
    if (drape->has_hat) {
        form_put_nothing(fit, drape->pose->joint[JOINT_HEAD]);
        form_put_nothing(fit, drape->pose->joint[JOINT_HEAD]);
    } else {
        put_strap(fit, drape, OUTFIT_RIBBON_LEFT);
        put_strap(fit, drape, OUTFIT_RIBBON_RIGHT);
    }
    put_strap(fit, drape, OUTFIT_SASH_LEFT);
    put_strap(fit, drape, OUTFIT_SASH_RIGHT);
    put_scarf_end(fit, drape, OUTFIT_SCARF_LONG);
    put_scarf_end(fit, drape, OUTFIT_SCARF_SHORT);
}

/* the pattern of something long: letters are counted by it */
static void cut_pipe(int32_t cols, int32_t rows, uint8_t stuff) {
    const bool is_ribbon = stuff == STUFF_SASH;
    Vec3 points[TAIL_COLS * TAIL_ROWS];
    for (int32_t i = 0; i < cols * rows; i++) {
        const float turn = TAU_F * (float)(i % cols) / (float)cols;
        const float down = (float)(i / cols) / (float)(rows - 1);
        const float radius_m = is_ribbon ? 0.014f : 0.022f * (1.1f - down);
        points[i] = (Vec3){ radius_m * cosf(turn), radius_m * sinf(turn), -0.45f * down };
    }
    const FormCut cut = { cols, rows, true, stuff };
    form_cut(&cut, points);
}

/* ---- hakama ---- */

static void cut_skirt(void) {
    Vec3 points[SKIRT_COLS * SKIRT_ALL_ROWS];
    for (int32_t col = 0; col < SKIRT_COLS; col++) {
        const float turn_rad = TAU_F * (float)col / SKIRT_COLS;
        turn_cos[col] = cosf(turn_rad);
        turn_sin[col] = sinf(turn_rad);
        pleat_out[col] = pleat_at(turn_rad / SHAPE_RAD);
        soft_out[col] = sinf(9 * turn_rad) * shape_smooth(55, 75, turn_rad / SHAPE_RAD) *
                            shape_smooth(155, 135, turn_rad / SHAPE_RAD) +
                        sinf(9 * turn_rad) * shape_smooth(205, 225, turn_rad / SHAPE_RAD) *
                            shape_smooth(305, 285, turn_rad / SHAPE_RAD);
        for (int32_t row = 0; row < SKIRT_ALL_ROWS; row++) {
            const float down = (float)row / (SKIRT_ROWS - 1), wide_m = lerpf(0.12f, 0.30f, down);
            points[col + row * SKIRT_COLS] =
                (Vec3){ wide_m * turn_cos[col], wide_m * turn_sin[col], -0.92f * down };
        }
    }
    const FormCut cut = { SKIRT_COLS, SKIRT_ALL_ROWS, true, STUFF_HAKAMA };
    form_cut(&cut, points);
    set_lined_places(SKIRT_COLS, SKIRT_ROWS, SKIRT_ALL_ROWS);
}

/* 0..1 down to the edge; the lining goes on past 1 */
static void set_lined_places(int32_t cols, int32_t rows, int32_t all_rows) {
    Vec2 places[FORM_POINTS_MAX];
    for (int32_t i = 0; i < (cols + 1) * all_rows; i++) {
        places[i] = (Vec2){ (float)(i % (cols + 1)) / (float)cols,
                            (float)(i / (cols + 1)) / (float)(rows - 1) };
    }
    form_set_places(places);
}

/* A knife pleat: a long slope out and a short one back. stuff.glsl darkens by the same rule. */
static float pleat_at(float turn_deg) {
    for (int32_t i = 0; i < SHAPE_COUNT(PLEATS); i++) {
        const float *p = PLEATS[i];
        const float deg = turn_deg > p[1] + 0.01f ? turn_deg - 360 : turn_deg;
        for (float at = deg; at < deg + 361; at += 360) {
            if (at < p[0] || at > p[1]) {
                continue;
            }
            const float t = (at - p[0]) / (p[1] - p[0]), open = p[2] < 0 ? 1 - t : t;
            if (p[2] == 0) {
                return 1 - 2 * shape_smooth(0.62f, 1, fabsf(2 * t - 1));
            }
            return open < 1 - PLEAT_STEEP ? 2 * open / (1 - PLEAT_STEEP) - 1
                                          : 2 * (1 - open) / PLEAT_STEEP - 1;
        }
    }
    return 0;
}

static void put_skirt(FormFitting *fit, const Drape *drape) {
    Vec3 smooth[SKIRT_COLS * SKIRT_ROWS], points[SKIRT_COLS * SKIRT_ALL_ROWS];
    skirt_surface(drape, smooth);
    pleat_skirt(smooth, points);
    turn_in_hem(smooth, points);
    lay_by_sword(drape, under_sword(drape), CLOTH_OFF_SWORD_M, points, SKIRT_COLS * SKIRT_ALL_ROWS);
    form_put_points(fit, points);
}

/* PERF: first the twelve columns of the cloth are made smooth downwards, then every row across: a
 * twentieth of the work of a surface asked point by point. */
static void skirt_surface(const Drape *drape, Vec3 *points) {
    const ClothPiece *piece = &drape->cloth->cloth.pieces[OUTFIT_HAKAMA];
    const Vec3 pelvis = drape->pose->joint[JOINT_PELVIS];
    const BodyAxes *axes = &drape->pose->axes[TURNS_WITH_PELVIS];
    Vec3 column[SKIRT_NODE_COLS][SKIRT_ROWS];
    const float shown = drape->cloth->is_seated ? 1 : SKIRT_SHOWN; /* on the floor all of it */
    for (int32_t col = 0; col < SKIRT_NODE_COLS; col++) {
        Vec3 nodes[WAY_MAX];
        for (int32_t row = 0; row < piece->rows; row++) {
            nodes[row] =
                hero_cloth_at(drape->cloth, piece->first + col + row * piece->cols, drape->alpha);
        }
        for (int32_t row = 0; row < SKIRT_ROWS; row++) {
            column[col][row] = shape_way(nodes, piece->rows, shown * (float)row / (SKIRT_ROWS - 1));
        }
    }
    for (int32_t col = 0; col < SKIRT_COLS; col++) {
        const int32_t node = col / SKIRT_STEPS;
        const Vec3 *c[4];
        for (int32_t k = 0; k < 4; k++) {
            c[k] = column[(node + k + SKIRT_NODE_COLS - 1) % SKIRT_NODE_COLS];
        }
        for (int32_t row = 0; row < SKIRT_ROWS; row++) {
            const Vec3 four[4] = { c[0][row], c[1][row], c[2][row], c[3][row] };
            const Vec3 at = shape_curve(four, (float)(col % SKIRT_STEPS) / SKIRT_STEPS);
            points[col + row * SKIRT_COLS] = off_her_hips(axes, pelvis, at, col);
        }
    }
}

/* The cloth lies on the slim body of hero_body.h; the curve of her hips is given to it here. */
static Vec3 off_her_hips(const BodyAxes *axes, Vec3 pelvis, Vec3 at, int32_t col) {
    const Vec3 way = vec3_sub(at, pelvis);
    const float up_m = vec3_dot(way, axes->up);
    if (up_m < HIPS[SHAPE_COUNT(HIPS) - 1][0]) {
        return at;
    }
    float m[3];
    shape_measure(HIPS[0], SHAPE_COUNT(HIPS), 4, up_m, m);
    const float x = vec3_dot(way, axes->fwd), y = vec3_dot(way, axes->left);
    const float ahead = x > 0 ? m[1] : m[2];
    const float inside = (x / ahead) * (x / ahead) + (y / m[0]) * (y / m[0]);
    if (inside >= 1) {
        return at;
    }
    /* straight out to them, and the deeper it was the nearer to the place on them that this column
     * belongs to: at once there it would jump sideways */
    const float out = 1 / sqrtf(fmaxf(inside, 0.01f));
    const Vec3 beside = { x * out, y * out, up_m };
    const Vec3 on = { turn_cos[col] * (turn_cos[col] > 0 ? m[1] : m[2]), turn_sin[col] * m[0],
                      up_m };
    const float hold = shape_smooth(HIPS[SHAPE_COUNT(HIPS) - 1][0], -0.12f, up_m);
    const Vec3 there = vec3_lerp(beside, on, shape_smooth(1, HIPS_DEEP, inside));
    return vec3_lerp(at, vec3_add(pelvis, body_axes_vector(axes, there)), hold);
}

/* The ends of the sash lie on the hakama as it is drawn, not on the slimmer one of the cloth. */
static Vec3 beside_her_hips(const BodyAxes *axes, Vec3 pelvis, Vec3 at) {
    const Vec3 way = vec3_sub(at, pelvis);
    const float up_m = vec3_dot(way, axes->up), lowest_m = HIPS[SHAPE_COUNT(HIPS) - 1][0];
    float m[3];
    shape_measure(HIPS[0], SHAPE_COUNT(HIPS), 4, up_m, m);
    const float x = vec3_dot(way, axes->fwd), y = vec3_dot(way, axes->left);
    const float ahead = SASH_OFF_HIPS_M + (x > 0 ? m[1] : m[2]), aside = SASH_OFF_HIPS_M + m[0];
    const float share = sqrtf((x / ahead) * (x / ahead) + (y / aside) * (y / aside));
    const float off = clampf(1 / fmaxf(share, 0.3f) - 1, 0, 2) *
                      shape_smooth(lowest_m - 0.1f, lowest_m, up_m) *
                      shape_smooth(0.2f, 0.12f, up_m);
    const Vec3 level = vec3_add(vec3_scale(axes->fwd, x), vec3_scale(axes->left, y));
    return vec3_add(at, vec3_scale(level, off));
}

/* Pressed flat at the waist, deep at the hem. */
static void pleat_skirt(const Vec3 *smooth, Vec3 *points) {
    for (int32_t row = 0; row < SKIRT_ROWS; row++) {
        const float down = (float)row / (SKIRT_ROWS - 1);
        const float deep_m = lerpf(PLEAT_WAIST_M, PLEAT_HEM_M, down);
        const Vec3 *here = smooth + row * SKIRT_COLS;
        const Vec3 *above = row > 0 ? here - SKIRT_COLS : here;
        const Vec3 *below = row < SKIRT_ROWS - 1 ? here + SKIRT_COLS : here;
        for (int32_t col = 0; col < SKIRT_COLS; col++) {
            const Vec3 across =
                vec3_sub(here[(col + 2) % SKIRT_COLS], here[(col + SKIRT_COLS - 2) % SKIRT_COLS]);
            const Vec3 out = vec3_norm(vec3_cross(vec3_sub(below[col], above[col]), across));
            const float out_m = deep_m * pleat_out[col] + PLEAT_SOFT_M * down * soft_out[col];
            points[col + row * SKIRT_COLS] = vec3_add(here[col], vec3_scale(out, out_m));
        }
    }
}

/* The cloth goes on inside, up from the edge, so that one looks at a lining and not through her. It
 * lies behind the deepest of the pleats: beside their short sides it would shine through. */
static void turn_in_hem(const Vec3 *smooth, Vec3 *points) {
    const Vec3 *edge = smooth + (SKIRT_ROWS - 1) * SKIRT_COLS, *over = edge - SKIRT_COLS;
    for (int32_t col = 0; col < SKIRT_COLS; col++) {
        const Vec3 up = vec3_norm(vec3_sub(over[col], edge[col]));
        const Vec3 across =
            vec3_sub(edge[(col + 2) % SKIRT_COLS], edge[(col + SKIRT_COLS - 2) % SKIRT_COLS]);
        const Vec3 in = vec3_norm(vec3_cross(up, across));
        const Vec3 inside = vec3_add(edge[col], vec3_scale(in, 1.15f * PLEAT_HEM_M));
        for (int32_t i = 0; i < SKIRT_LINING_ROWS; i++) {
            points[col + (SKIRT_ROWS + i) * SKIRT_COLS] =
                vec3_add(inside, vec3_scale(up, LINING_UP_M * (float)i));
        }
    }
}

/* Cloth does not go through the sword she wears: it is moved along `out` to that side of it. A
 * tenth of the way is left, so that what lay deeper still does. */
static void lay_by_sword(const Drape *drape, Vec3 out, Vec2 room, Vec3 *points, int32_t count) {
    for (int32_t i = 0; i < count; i++) {
        const float way_m = hero_katana_clear_m(drape->katana, points[i], out, room.x);
        points[i] = vec3_add(points[i], vec3_scale(out, 0.9f * fminf(way_m, room.y)));
    }
}

/* The sheath lies on her hakama and on the ends of the sash: down and in towards her. */
static Vec3 under_sword(const Drape *drape) {
    const BodyAxes *hips = &drape->pose->axes[TURNS_WITH_PELVIS];
    return vec3_norm(vec3_sub(vec3_scale(hips->left, -0.5f), hips->up));
}

/* ---- sleeves ---- */

typedef struct { /* an arm in its sleeve: along it 0 shoulder .. 1 wrist */
    Vec3 middle[SLEEVE_ROWS], along[SLEEVE_ROWS];
    Vec3 bag[SLEEVE_ROWS];  /* from the middle to the lower edge */
    Vec3 down[SLEEVE_ROWS]; /* unit, square to the arm: where it hangs */
} SleeveArm;

static void lay_arm(const Drape *drape, int32_t side, SleeveArm *arm);
static void ease_folded_bag(float straight, SleeveArm *arm);
static void find_down(const BodyAxes *chest, SleeveArm *arm);
static float evenly(const Vec3 *way, int32_t count, float share);
static void sleeve_ring(const SleeveArm *arm, int32_t row, float smaller_m, Vec3 *points);
static float sleeve_below(int32_t col);

static void put_sleeve(FormFitting *fit, const Drape *drape, int32_t side) {
    SleeveArm arm;
    lay_arm(drape, side, &arm);
    Vec3 points[SLEEVE_ALL_ROWS * SLEEVE_COLS];
    for (int32_t row = 0; row < SLEEVE_ROWS; row++) {
        sleeve_ring(&arm, row, 0, points + row * SLEEVE_COLS);
    }
    /* its inside, up to where it closes round the arm */
    for (int32_t i = 0; i < SLEEVE_LINING_ROWS; i++) {
        Vec3 *ring = points + (SLEEVE_ROWS + i) * SLEEVE_COLS;
        sleeve_ring(&arm, SLEEVE_ROWS - 1 - (i > 0), LINING_IN_M, ring);
        for (int32_t col = 0; col < SLEEVE_COLS && i == SLEEVE_LINING_ROWS - 1; col++) {
            ring[col] = vec3_lerp(arm.middle[SLEEVE_ROWS - 2], ring[col], 0.02f);
        }
    }
    if (side == SIDE_LEFT) { /* what hangs lies over the sword; round the arm it stays */
        Vec3 over[SLEEVE_ALL_ROWS * SLEEVE_COLS];
        memcpy(over, points, sizeof over);
        lay_by_sword(drape, drape->pose->axes[TURNS_WITH_PELVIS].left, CLOTH_OFF_SWORD_M, over,
                     SLEEVE_ALL_ROWS * SLEEVE_COLS);
        for (int32_t i = 0; i < SLEEVE_ALL_ROWS * SLEEVE_COLS; i++) {
            const float hang = shape_smooth(SLEEVE_ROUND_ARM, 1, sleeve_below(i % SLEEVE_COLS));
            points[i] = vec3_lerp(points[i], over[i], hang);
        }
    }
    form_put_points(fit, points);
}

static void lay_arm(const Drape *drape, int32_t side, SleeveArm *arm) {
    const Vec3 *joint = drape->pose->joint;
    const BodyAxes *chest = &drape->pose->axes[TURNS_WITH_CHEST];
    const Vec3 shoulder = joint[JOINT_SHOULDER + side], elbow = joint[JOINT_ELBOW + side];
    const Vec3 wrist = drape->wrist[side];
    const Vec3 moved = vec3_sub(wrist, drape->wrist_was[side]);
    /* from inside her trunk */
    const Vec3 in =
        vec3_add(vec3_scale(chest->left, -0.055f * side_sign(side)), vec3_scale(chest->up, 0.014f));
    const Vec3 seam = vec3_sub(shoulder, vec3_scale(chest->up, SHOULDER_FALLS_M));
    const Vec3 way[ARM_POINTS] = {
        vec3_add(shoulder, in),           seam,
        vec3_lerp(shoulder, elbow, 0.5f), elbow,
        vec3_lerp(elbow, wrist, 0.5f),    vec3_lerp(elbow, wrist, 0.98f)
    };
    const ClothPiece *piece = &drape->cloth->cloth.pieces[OUTFIT_SLEEVE_LEFT + side];
    Vec3 hem[WAY_MAX];
    for (int32_t col = 0; col < piece->cols; col++) {
        /* it goes with the arm where that is held off her for the picture */
        const float share = (float)(col + 1) / (float)piece->cols;
        const int32_t node = piece->first + col + (piece->rows - 1) * piece->cols;
        hem[col] =
            vec3_add(hero_cloth_at(drape->cloth, node, drape->alpha), vec3_scale(moved, share));
    }
    for (int32_t row = 0; row < SLEEVE_ROWS; row++) {
        const float t = (float)row / (SLEEVE_ROWS - 1);
        const float on_way = evenly(way, ARM_POINTS, t);
        const Vec3 at = shape_way(way, ARM_POINTS, on_way);
        const Vec3 along =
            vec3_norm(vec3_sub(shape_way(way, ARM_POINTS, fminf(on_way + 0.09f, 1)),
                               shape_way(way, ARM_POINTS, fmaxf(on_way - 0.09f, 0))));
        const float on_cloth = clampf((t - SLEEVE_HANGS_FROM) / (1 - SLEEVE_HANGS_FROM), 0, 1);
        Vec3 bag = vec3_sub(shape_way(hem, piece->cols, on_cloth), at);
        bag.z *= bag.z > 0 ? SLEEVE_FLIES_UP : 1;
        const float along_m = vec3_dot(bag, along);
        const Vec3 off = vec3_sub(bag, vec3_scale(along, along_m));
        const float hangs = SLEEVE_LONG * shape_smooth(SLEEVE_HANGS_FROM - 0.12f, 0.75f, t) *
                            lerpf(1, SLEEVE_CORNER, shape_smooth(0.80f, 1, t));
        arm->middle[row] = at;
        arm->along[row] = along;
        /* it may trail behind along the arm, but never lie over her hand */
        const float trails_m = clampf(along_m, -0.10f, 0.01f) * hangs;
        arm->bag[row] = vec3_add(vec3_scale(off, hangs), vec3_scale(along, trails_m));
        if (row == 0) { /* closed, inside her */
            arm->bag[row] = (Vec3){ 0, 0, 0 };
        }
    }
    if (drape->cloth
            ->is_seated) { /* out of an arm held up the bag hangs along it, the cuff round it */
        const float up = shape_smooth(0.35f, 0.85f, vec3_norm(vec3_sub(wrist, elbow)).z);
        for (int32_t row = 1; row < SLEEVE_ROWS; row++) {
            const float by_wrist = shape_smooth(0.55f, 0.95f, (float)row / (SLEEVE_ROWS - 1));
            arm->bag[row] = vec3_scale(arm->bag[row], 1 - 0.72f * up * by_wrist);
        }
    }
    ease_folded_bag(
        vec3_dot(vec3_norm(vec3_sub(elbow, shoulder)), vec3_norm(vec3_sub(wrist, elbow))), arm);
    find_down(chest, arm);
}

/* With the arm folded sharply the bag hangs from the elbow alone, a spike out of a pipe: then the
 * rows beside it take their part. `straight`: 1 a stretched arm, -1 one folded flat. */
static void ease_folded_bag(float straight, SleeveArm *arm) {
    const float share = 0.5f * shape_smooth(-0.25f, -0.65f, straight);
    for (int32_t pass = 0; pass < 6 && share > 0; pass++) {
        Vec3 was[SLEEVE_ROWS];
        memcpy(was, arm->bag, sizeof was);
        for (int32_t row = 1; row < SLEEVE_ROWS - 1; row++) {
            arm->bag[row] = vec3_lerp(was[row], vec3_lerp(was[row - 1], was[row + 1], 0.5f), share);
        }
    }
}

/* Where the arm points along the cloth that hangs from it, the bag is short and its own way spins
 * round. So a direction is carried down the arm from her shoulder, back and down, and the bag turns
 * it as far as it is long; all of the sleeve together, or it would be wrung. */
static void find_down(const BodyAxes *chest, SleeveArm *arm) {
    Vec3 carried[SLEEVE_ROWS], square[SLEEVE_ROWS];
    Vec3 way = vec3_add(chest->fwd, chest->up);
    Vec2 mean = { SLEEVE_FIRM_M, 0 };
    for (int32_t row = 0; row < SLEEVE_ROWS; row++) {
        const Vec3 along = arm->along[row], bag = arm->bag[row];
        way = vec3_norm(vec3_sub(way, vec3_scale(along, vec3_dot(way, along))));
        carried[row] = way;
        square[row] = vec3_cross(along, way);
        mean.x += vec3_dot(bag, way) / SLEEVE_ROWS;
        mean.y += vec3_dot(bag, square[row]) / SLEEVE_ROWS;
    }
    for (int32_t row = 0; row < SLEEVE_ROWS; row++) {
        const float x = mean.x + vec3_dot(arm->bag[row], carried[row]);
        const float y = mean.y + vec3_dot(arm->bag[row], square[row]);
        arm->down[row] =
            vec3_norm(vec3_add(vec3_scale(carried[row], x), vec3_scale(square[row], y)));
    }
}

/* where on a way a share of its length is: its points do not lie at equal distances */
static float evenly(const Vec3 *way, int32_t count, float share) {
    float long_m[WAY_MAX] = { 0 };
    for (int32_t i = 1; i < count; i++) {
        long_m[i] = long_m[i - 1] + vec3_len(vec3_sub(way[i], way[i - 1]));
    }
    const float at_m = share * long_m[count - 1];
    int32_t i = 1;
    while (i < count - 1 && long_m[i] < at_m) {
        i++;
    }
    const float step_m = fmaxf(long_m[i] - long_m[i - 1], 1e-6f);
    return ((float)(i - 1) + (at_m - long_m[i - 1]) / step_m) / (float)(count - 1);
}

/* 0 over the arm .. 1 at the lower edge of the bag */
static float sleeve_below(int32_t col) {
    return 0.5f - 0.5f * cosf(TAU_F * (float)col / SLEEVE_COLS);
}

/* Round the arm above, down both sides of the bag and round its lower edge. */
static void sleeve_ring(const SleeveArm *arm, int32_t row, float smaller_m, Vec3 *points) {
    const float t = (float)row / (SLEEVE_ROWS - 1);
    const float radius_m =
        lerpf(lerpf(SLEEVE_IN_HER_M, SLEEVE_BY_SHOULDER_M, shape_smooth(0, 0.22f, t)),
              SLEEVE_BY_WRIST_M, shape_smooth(0.2f, 0.6f, t)) -
        smaller_m;
    const Vec3 down = arm->down[row], side = vec3_cross(arm->along[row], down);
    /* what flies up against the rest of the sleeve would draw its lower edge through her arm */
    const float against_m = fminf(vec3_dot(arm->bag[row], down), 0);
    const Vec3 bag = vec3_sub(arm->bag[row], vec3_scale(down, against_m));
    const float bag_m = vec3_len(bag), long_m = fmaxf(bag_m - smaller_m, 0);
    const float full = row == 0 ? 0.02f : 1;
    /* flat only where the bag hangs the way the ring looks */
    const float flat = shape_smooth(0.05f, 0.18f, vec3_dot(bag, down) - smaller_m);
    for (int32_t col = 0; col < SLEEVE_COLS; col++) {
        const float turn = TAU_F * (float)col / SLEEVE_COLS;
        const float thick_m = lerpf(radius_m, fminf(radius_m, SLEEVE_BAG_M),
                                    flat * shape_smooth(0.3f, 1, sleeve_below(col)));
        const Vec3 round = vec3_add(vec3_scale(side, thick_m * sinf(turn)),
                                    vec3_scale(down, -radius_m * cosf(turn)));
        const float hang = shape_smooth(SLEEVE_ROUND_ARM, 1, sleeve_below(col));
        points[col] = vec3_add(arm->middle[row],
                               vec3_add(vec3_scale(round, full),
                                        vec3_scale(bag, hang * long_m / fmaxf(bag_m, 1e-6f))));
    }
}

/* ---- hair, ribbon and sash ---- */

/* the nodes of a strip that is one node wide, from where it is tied */
static int32_t way_of(const Drape *drape, OutfitPart part, Vec3 *way) {
    const ClothPiece *piece = &drape->cloth->cloth.pieces[part];
    int32_t count = 0;
    if (part != OUTFIT_TAIL) {
        way[count++] = part < OUTFIT_SLEEVE_LEFT ? drape->bow : drape->knot;
    }
    for (int32_t row = 0; row < piece->rows; row++) {
        way[count++] = hero_cloth_at(drape->cloth, piece->first + row, drape->alpha);
    }
    return count;
}

/* The directions along a way and square to it, carried on from point to point: asked for anew at
 * each one they would spin where the way passes the direction asked for. */
static void carry_sides(const Vec3 *middles, int32_t count, Vec3 first, Vec3 *alongs, Vec3 *sides) {
    Vec3 side = first;
    for (int32_t i = 0; i < count; i++) {
        const Vec3 along =
            vec3_norm(vec3_sub(middles[i < count - 1 ? i + 1 : i], middles[i > 0 ? i - 1 : i]));
        side = vec3_norm(vec3_sub(side, vec3_scale(along, vec3_dot(side, along))));
        alongs[i] = along;
        sides[i] = side;
    }
}

static void put_tail(FormFitting *fit, const Drape *drape) {
    Vec3 way[WAY_MAX], middle[TAIL_ROWS], along[TAIL_ROWS], side[TAIL_ROWS];
    const int32_t count = way_of(drape, OUTFIT_TAIL, way);
    const BodyAxes *head = &drape->pose->axes[TURNS_WITH_HEAD];
    way[0] = vec3_add(drape->pose->joint[JOINT_HEAD], body_axes_vector(head, HEAD_TIE_M));
    MeshRing rings[TAIL_ROWS];
    Vec3 points[TAIL_ROWS * TAIL_COLS];
    for (int32_t row = 0; row < TAIL_ROWS; row++) {
        middle[row] = shape_way(way, count, (float)row / (TAIL_ROWS - 1));
    }
    carry_sides(middle, TAIL_ROWS, head->left, along, side);
    for (int32_t row = 0; row < TAIL_ROWS; row++) {
        float radius_m;
        shape_measure(TAIL_RADIUS[0], SHAPE_COUNT(TAIL_RADIUS), 2, (float)row / (TAIL_ROWS - 1),
                      &radius_m);
        rings[row] =
            shape_ring(middle[row], along[row], side[row], (Vec2){ radius_m, 0.85f * radius_m });
    }
    mesh_net_round(rings, TAIL_ROWS, TAIL_COLS, points);
    form_put_points(fit, points);

    for (int32_t i = 0; i < STRANDS; i++) {
        /* beside it: which way off its middle, how far, where it ends, its radius */
        const float s[4] = { 16.4f * (float)i * 7 + 14 * hash_unit(i, 1, 0x7461696Cu),
                             lerpf(0.012f, 0.050f, hash_unit(i, 2, 0x7461696Cu)),
                             lerpf(0.70f, 1, sqrtf(hash_unit(i, 3, 0x7461696Cu))),
                             lerpf(0.0016f, 0.0068f, hash_unit(i, 4, 0x7461696Cu)) };
        const float turn = s[0] * SHAPE_RAD;
        for (int32_t row = 0; row < STRAND_ROWS; row++) {
            const float t = (float)row / (STRAND_ROWS - 1), down = lerpf(0.04f, s[2], t);
            const int32_t at = (int32_t)(down * (TAIL_ROWS - 1) + 0.5f);
            const Vec3 other = vec3_cross(side[at], along[at]);
            const Vec3 off = vec3_add(vec3_scale(side[at], cosf(turn + 1.6f * t)),
                                      vec3_scale(other, sinf(turn + 1.6f * t)));
            float radius_m;
            shape_measure(TAIL_RADIUS[0], SHAPE_COUNT(TAIL_RADIUS), 2, down, &radius_m);
            /* in the tail at first, then beside it, its end free */
            const float off_m = lerpf(0.72f * radius_m, s[1], shape_smooth(0.35f, 1, t));
            const float thick_m =
                s[3] * (0.5f + 0.5f * shape_smooth(0, 0.3f, t)) * sqrtf(1.0004f - t * t);
            rings[row] = shape_ring(vec3_add(shape_way(way, count, down), vec3_scale(off, off_m)),
                                    along[at], off, (Vec2){ 0.7f * thick_m, thick_m });
        }
        mesh_net_round(rings, STRAND_ROWS, STRAND_COLS, points);
        form_put_points(fit, points);
    }
}

/* flat, narrow where it comes out of the knot */
static void put_strap(FormFitting *fit, const Drape *drape, OutfitPart part) {
    const bool is_ribbon = part < OUTFIT_SLEEVE_LEFT;
    const BodyAxes *axes = &drape->pose->axes[is_ribbon ? TURNS_WITH_HEAD : TURNS_WITH_PELVIS];
    Vec3 way[WAY_MAX], middle[STRAP_ROWS], along[STRAP_ROWS], side[STRAP_ROWS];
    const int32_t count = way_of(drape, part, way);
    for (int32_t row = 0; row < STRAP_ROWS; row++) {
        middle[row] = shape_way(way, count, (float)row / (STRAP_ROWS - 1));
        if (!is_ribbon) {
            middle[row] = beside_her_hips(axes, drape->pose->joint[JOINT_PELVIS], middle[row]);
        }
    }
    if (!is_ribbon) {
        lay_by_sword(drape, under_sword(drape), SASH_OFF_SWORD_M, middle, STRAP_ROWS);
    }
    carry_sides(middle, STRAP_ROWS, axes->left, along, side);
    MeshRing rings[STRAP_ROWS];
    Vec3 points[STRAP_ROWS * STRAP_COLS];
    for (int32_t row = 0; row < STRAP_ROWS; row++) {
        const float t = (float)row / (STRAP_ROWS - 1);
        const bool is_end = row == 0 || row == STRAP_ROWS - 1;
        const float half_m =
            (is_ribbon ? RIBBON_HALF_M : SASH_HALF_M) * lerpf(0.4f, 1, shape_smooth(0, 0.45f, t));
        rings[row] = shape_ring(middle[row], along[row], side[row],
                                (Vec2){ half_m, is_end ? 1e-4f : STRAP_THICK_M });
    }
    mesh_net_round(rings, STRAP_ROWS, STRAP_COLS, points);
    form_put_points(fit, points);
}

/* ---- scarf ---- */

static void cut_scarf_end(void) {
    Vec3 points[END_COLS * END_ROWS];
    for (int32_t i = 0; i < END_COLS * END_ROWS; i++) {
        const float turn = TAU_F * (float)(i % END_COLS) / END_COLS;
        points[i] = (Vec3){ 0.032f * cosf(turn), 0.032f * sinf(turn),
                            -0.70f * (float)(i / END_COLS) / (END_ROWS - 1) };
    }
    const FormCut cut = { END_COLS, END_ROWS, true, STUFF_SCARF };
    form_cut(&cut, points);
}

/* They hang to the right of her hair and behind the rest: how far `at` has to go along `out` to
 * pass a piece of cloth that it is near to. One that lies far behind it is in nobody's way. */
static float way_past_m(const Drape *drape, const Past *past, Vec3 at) {
    const ClothPiece *other = &drape->cloth->cloth.pieces[past->part];
    const float room_m = past->room_m;
    float way_m = 0;
    for (int32_t node = 0; node < other->cols * other->rows; node++) {
        const Vec3 off =
            vec3_sub(at, hero_cloth_at(drape->cloth, other->first + node, drape->alpha));
        const float over_m = vec3_dot(off, past->out);
        const float beside_m = vec3_len(vec3_sub(off, vec3_scale(past->out, over_m)));
        way_m = fmaxf(way_m, (room_m - over_m) * shape_smooth(2.4f * room_m, room_m, beside_m) *
                                 shape_smooth(-2.4f * room_m, -room_m, over_m));
    }
    return way_m;
}

/* Between the two edges that the cloth has the rest of it lies in folds: deep where it comes out of
 * the knot, shallow at its end. */
static void put_scarf_end(FormFitting *fit, const Drape *drape, OutfitPart part) {
    const ClothPiece *piece = &drape->cloth->cloth.pieces[part];
    const BodyAxes *hips = &drape->pose->axes[TURNS_WITH_PELVIS];
    Vec3 edge[2][WAY_MAX], points[END_COLS * END_ROWS];
    for (int32_t i = 0; i < piece->cols * piece->rows; i++) {
        edge[i % piece->cols][i / piece->cols] =
            hero_cloth_at(drape->cloth, piece->first + i, drape->alpha);
    }
    const Vec3 behind = vec3_scale(hips->fwd, -1);
    const Past pasts[] = {
        { OUTFIT_SASH_LEFT, behind, 0.040f },
        { OUTFIT_SASH_RIGHT, behind, 0.040f },
        { OUTFIT_SLEEVE_RIGHT, behind, 0.100f },
        { OUTFIT_SLEEVE_LEFT, behind, 0.100f },
        { OUTFIT_TAIL, vec3_scale(drape->pose->axes[TURNS_WITH_CHEST].left, -1), 0.066f },
    };
    /* both edges go together: pushed one by one they would stretch the cloth to a sail */
    Vec3 pushed[WAY_MAX + 1] = { { 0, 0, 0 } };
    for (int32_t row = 1; row < piece->rows; row++) {
        const Vec3 middle = vec3_lerp(edge[0][row], edge[1][row], 0.5f);
        pushed[row] =
            vec3_sub(beside_her_hips(hips, drape->pose->joint[JOINT_PELVIS], middle), middle);
        for (int32_t i = 0; i <= 2 * SHAPE_COUNT(pasts); i++) { /* twice, and the sword at last */
            const Vec3 a = vec3_add(edge[0][row], pushed[row]),
                       b = vec3_add(edge[1][row], pushed[row]);
            const bool is_sword = i == 2 * SHAPE_COUNT(pasts);
            const Past *past = &pasts[i % SHAPE_COUNT(pasts)];
            const float way_m = is_sword
                                    ? fmaxf(hero_katana_clear_m(drape->katana, a, behind, 0.030f),
                                            hero_katana_clear_m(drape->katana, b, behind, 0.030f))
                                    : fmaxf(way_past_m(drape, past, a), way_past_m(drape, past, b));
            pushed[row] = vec3_add(
                pushed[row], vec3_scale(is_sword ? behind : past->out, fminf(way_m, PAST_MOST_M)));
        }
        const float most = PAST_MOST_M / fmaxf(vec3_len(pushed[row]), PAST_MOST_M);
        pushed[row] = vec3_scale(pushed[row], most);
    }
    pushed[piece->rows] = pushed[piece->rows - 1];
    for (int32_t row = 1; row < piece->rows; row++) {
        const Vec3 round = vec3_lerp(pushed[row - 1], pushed[row + 1], 0.5f);
        const Vec3 by = vec3_lerp(pushed[row], round, 0.5f);
        edge[0][row] = vec3_add(edge[0][row], by);
        edge[1][row] = vec3_add(edge[1][row], by);
    }
    for (int32_t row = 0; row < END_ROWS; row++) {
        const float t = (float)row / (END_ROWS - 1);
        const Vec3 a = shape_way(edge[0], piece->rows, t), b = shape_way(edge[1], piece->rows, t);
        const Vec3 along = vec3_sub(shape_way(edge[0], piece->rows, fminf(t + 0.03f, 1)),
                                    shape_way(edge[0], piece->rows, fmaxf(t - 0.03f, 0)));
        const Vec3 wide = vec3_sub(b, a); /* cloth is gathered, but it is no thread */
        const float half_m =
            fmaxf(0.58f * vec3_len(wide), lerpf(0.020f, 0.036f, shape_smooth(0, 0.3f, t)));
        const Vec3 half = vec3_scale(vec3_norm(wide), half_m), middle = vec3_lerp(a, b, 0.5f);
        const Vec3 across_it = vec3_norm(vec3_cross(half, along));
        /* its folds stand away from her */
        const float away = shape_smooth(-0.3f, 0.3f, vec3_dot(across_it, behind));
        const bool is_end = row == 0 || row == END_ROWS - 1;
        const float deep_m = lerpf(0.013f, 0.0045f, shape_smooth(0, 0.8f, t));
        for (int32_t col = 0; col < END_COLS; col++) {
            const float turn = TAU_F * (float)col / END_COLS, across = cosf(turn);
            const float wave =
                sinf(5.2f * across + 3.0f * t + (float)part) * (0.75f + 0.25f * sinf(9 * t));
            const float off_m =
                deep_m * (wave + 2 * away - 1) + (is_end ? 1e-4f : 0.0026f) * sinf(turn);
            points[col + row * END_COLS] =
                vec3_add(middle, vec3_add(vec3_scale(half, across), vec3_scale(across_it, off_m)));
        }
    }
    form_put_points(fit, points);
}
