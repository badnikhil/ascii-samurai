#include "hero_hakama.h"

#include <math.h>

#include "hero_dress.h"
#include "hero_mesh.h"
#include "hero_shape.h"

#define SKIRT_COLS 120 /* 3 degrees each */
#define SKIRT_ROWS 16
#define SKIRT_SHOWN 0.84f   /* of the cloth's length: its hem leaves the feet to be seen */
#define SKIRT_LINING_ROWS 2 /* turned in at the hem */
#define SKIRT_NODE_COLS 24
#define SKIRT_STEPS (SKIRT_COLS / SKIRT_NODE_COLS)
#define SKIRT_ALL_ROWS (SKIRT_ROWS + SKIRT_LINING_ROWS)
#define NODE_ROWS_MAX 12 /* of its cloth */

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
/* clang-format on */
#define HIPS_DEEP 0.4f   /* (share of the way out of them)^2 */
#define GATHERED_M 0.02f /* across ten columns */
#define SPREAD_M 0.12f
#define SEAM_COLS 4 /* to either side of the middle */
#define PLEAT_WAIST_M 0.0015f
#define PLEAT_HEM_M 0.030f
#define PLEAT_SOFT_M 0.010f /* loose folds at her sides, at the hem */
#define LINING_UP_M 0.030f  /* from row to row */
#define SASH_OFF_HIPS_M 0.022f
/* how far off the sword it is laid, and how far it is moved at most */
static const Vec2 CLOTH_OFF_SWORD_M = { DRAPE_OFF_SWORD_M, DRAPE_OFF_SWORD_MOST_M };
/* From her hip joints to the mouth of the sheath. One that she carries in her hand does not lie on
 * the cloth: it would press the whole skirt out of the sash. */
#define SWORD_WORN_M 0.28f
#define SWORD_CARRIED_M 0.31f
/* The cloth yields to her hands and to the sleeves that hang before it: it lies so far under their
 * middle, beside them it comes up again, and what is farther before them is another fold. */
#define UNDER_HAND_M 0.030f
#define UNDER_SLEEVE_M 0.020f
#define HAND_WIDE_M 0.040f
#define YIELDS_WIDE_M 0.160f
#define YIELDS_MOST_M 0.12f
#define SLEEVE_HANGS_M 0.18f

static float pleat_out[SKIRT_COLS]; /* -1..1: how far each column stands out */
static float soft_out[SKIRT_COLS];
static float turn_cos[SKIRT_COLS], turn_sin[SKIRT_COLS];
#define HIPS_FINE 256
static float hips_fine[HIPS_FINE][3];

static float pleat_at(float turn_deg);
static void set_lined_places(int32_t cols, int32_t rows, int32_t all_rows);
static void skirt_columns(const Drape *drape, Vec3 column[SKIRT_NODE_COLS][SKIRT_ROWS]);
static void skirt_surface(const Drape *drape, Vec3 *points);
static void hips_at(float up_m, float out[3]);
static Vec3 off_her_hips(const BodyAxes *axes, Vec3 pelvis, Vec3 at, int32_t col);
static Vec3 stands_out(const Vec3 *row, int32_t col, Vec3 down);
static void pleat_skirt(const Vec3 *smooth, Vec3 *points);
static void turn_in_hem(const Vec3 *smooth, Vec3 *points);

void hero_hakama_cut(void) {
    for (int32_t i = 0; i < HIPS_FINE; i++) {
        const float up_m =
            lerpf(HIPS[SHAPE_COUNT(HIPS) - 1][0], HIPS[0][0], (float)i / (HIPS_FINE - 1));
        shape_measure(HIPS[0], SHAPE_COUNT(HIPS), 4, up_m, hips_fine[i]);
    }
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

/* 0..1 down to the edge; the lining goes on past 1 */
static void set_lined_places(int32_t cols, int32_t rows, int32_t all_rows) {
    Vec2 places[FORM_POINTS_MAX];
    for (int32_t i = 0; i < (cols + 1) * all_rows; i++) {
        places[i] = (Vec2){ (float)(i % (cols + 1)) / (float)cols,
                            (float)(i / (cols + 1)) / (float)(rows - 1) };
    }
    form_set_places(places);
}

/* What presses on the cloth: from `from` along `along`, and hanging down from there. */
typedef struct {
    Vec3 from, along, down;
    float under_m;
} Presser;

static void yield_to(const Presser *presser, const BodyPose *pose, int32_t side, Vec3 *points) {
    const Vec3 hip = pose->joint[JOINT_HIP + side];
    const Vec3 thigh = vec3_sub(pose->joint[JOINT_KNEE + side], hip);
    const Vec3 middle = vec3_add(presser->from, vec3_scale(presser->along, 0.5f));
    const float on_thigh = clampf(vec3_dot(vec3_sub(middle, hip), thigh) / vec3_dot(thigh, thigh),
                                  -0.3f, 1);
    const Vec3 out = vec3_norm(vec3_sub(middle, vec3_add(hip, vec3_scale(thigh, on_thigh))));
    const float along2 = fmaxf(vec3_dot(presser->along, presser->along), 1e-6f);
    const float down2 = fmaxf(vec3_dot(presser->down, presser->down), 1e-6f);
    const BodyAxes *hips = &pose->axes[TURNS_WITH_PELVIS];
    for (int32_t i = SKIRT_COLS; i < SKIRT_COLS * SKIRT_ALL_ROWS; i++) { /* not the sewn-in row */
        const Vec3 at = vec3_sub(points[i], presser->from);
        const Vec3 on = vec3_scale(presser->along,
                                   clampf(vec3_dot(at, presser->along) / along2, 0, 1));
        const Vec3 hangs = vec3_scale(
            presser->down,
            clampf(vec3_dot(vec3_sub(at, on), presser->down) / down2, 0, 1));
        const Vec3 off = vec3_sub(at, vec3_add(on, hangs));
        const float over_m = vec3_dot(off, out);
        const float beside_m = vec3_len(vec3_sub(off, vec3_scale(out, over_m)));
        const float way_m = fminf(over_m + presser->under_m, YIELDS_MOST_M) *
                            shape_smooth(YIELDS_WIDE_M, HAND_WIDE_M, beside_m) *
                            shape_smooth(1.5f * YIELDS_MOST_M, YIELDS_MOST_M, over_m);
        if (way_m > 0) {
            points[i] = off_her_hips(hips, pose->joint[JOINT_PELVIS],
                                     vec3_sub(points[i], vec3_scale(out, way_m)), i % SKIRT_COLS);
        }
    }
}

static void yield_to_arms(const Drape *drape, Vec3 *points) {
    const BodyPose *pose = drape->pose;
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        const Vec3 elbow = pose->joint[JOINT_ELBOW + side], wrist = drape->wrist[side];
        const Vec3 fingers =
            vec3_sub(pose->joint[JOINT_HAND + side], pose->joint[JOINT_WRIST + side]);
        const Presser sleeve = { elbow, vec3_sub(wrist, elbow), { 0, 0, -SLEEVE_HANGS_M },
                                 UNDER_SLEEVE_M };
        const Presser hand = { wrist, fingers, { 0, 0, 0 }, UNDER_HAND_M };
        yield_to(&sleeve, pose, side, points);
        yield_to(&hand, pose, side, points);
    }
}

void hero_hakama_put(FormFitting *fit, const Drape *drape) {
    Vec3 smooth[SKIRT_COLS * SKIRT_ROWS], points[SKIRT_COLS * SKIRT_ALL_ROWS];
    skirt_surface(drape, smooth);
    pleat_skirt(smooth, points);
    turn_in_hem(smooth, points);
    const Vec3 mouth = vec3_sub(drape->katana->worn.at, drape->pose->joint[JOINT_PELVIS]);
    const float worn = shape_smooth(SWORD_CARRIED_M, SWORD_WORN_M, vec3_len(mouth));
    hero_katana_lay_by(drape->katana, hero_katana_under(&drape->pose->axes[TURNS_WITH_PELVIS]),
                       vec2_scale(CLOTH_OFF_SWORD_M, worn), points + SKIRT_COLS,
                       SKIRT_COLS * (SKIRT_ALL_ROWS - 1)); /* the first row is in her sash */
    yield_to_arms(drape, points);
    form_put_points(fit, points);
}

/* PERF: first the columns of the cloth are made smooth downwards, then every row across: a
 * twentieth of the work of a surface asked point by point. */
static void skirt_surface(const Drape *drape, Vec3 *points) {
    const Vec3 pelvis = drape->pose->joint[JOINT_PELVIS];
    const BodyAxes *axes = &drape->pose->axes[TURNS_WITH_PELVIS];
    Vec3 column[SKIRT_NODE_COLS][SKIRT_ROWS];
    skirt_columns(drape, column);
    float weight[SKIRT_STEPS][4];
    for (int32_t step = 0; step < SKIRT_STEPS; step++) {
        shape_weights((float)step / SKIRT_STEPS, weight[step]);
    }
    for (int32_t row = 0; row < SKIRT_ROWS; row++) {
        Vec3 *here = points + row * SKIRT_COLS;
        for (int32_t node = 0; node < SKIRT_NODE_COLS; node++) {
            const Vec3 a = column[(node + SKIRT_NODE_COLS - 1) % SKIRT_NODE_COLS][row];
            const Vec3 b = column[node][row], c = column[(node + 1) % SKIRT_NODE_COLS][row];
            const Vec3 d = column[(node + 2) % SKIRT_NODE_COLS][row];
            for (int32_t step = 0; step < SKIRT_STEPS; step++) {
                const float *w = weight[step];
                here[node * SKIRT_STEPS + step] =
                    (Vec3){ w[0] * a.x + w[1] * b.x + w[2] * c.x + w[3] * d.x,
                            w[0] * a.y + w[1] * b.y + w[2] * c.y + w[3] * d.y,
                            w[0] * a.z + w[1] * b.z + w[2] * c.z + w[3] * d.z };
            }
        }
        for (int32_t col = 0; col < SKIRT_COLS; col++) {
            here[col] = off_her_hips(axes, pelvis, here[col], col);
        }
    }
}

/* each column of the cloth's nodes, smooth from the waist to the hem */
static void skirt_columns(const Drape *drape, Vec3 column[SKIRT_NODE_COLS][SKIRT_ROWS]) {
    const ClothPiece *piece = &drape->cloth->cloth.pieces[OUTFIT_HAKAMA];
    /* on the floor all of it */
    const float shown = lerpf(SKIRT_SHOWN, 1, hero_cloth_seated(drape->cloth));
    for (int32_t col = 0; col < SKIRT_NODE_COLS; col++) {
        Vec3 nodes[NODE_ROWS_MAX];
        for (int32_t row = 0; row < piece->rows; row++) {
            nodes[row] =
                hero_cloth_at(drape->cloth, piece->first + col + row * piece->cols, drape->alpha);
        }
        for (int32_t row = 0; row < SKIRT_ROWS; row++) {
            column[col][row] = shape_way(nodes, piece->rows, shown * (float)row / (SKIRT_ROWS - 1));
        }
    }
}

/* PERF: HIPS, asked for every point of the hakama, from a table so fine that it is the same */
static void hips_at(float up_m, float out[3]) {
    const float lowest_m = HIPS[SHAPE_COUNT(HIPS) - 1][0], high_m = HIPS[0][0] - lowest_m;
    const float at = clampf((up_m - lowest_m) / high_m, 0, 1) * (HIPS_FINE - 1);
    const int32_t i = at < HIPS_FINE - 2 ? (int32_t)at : HIPS_FINE - 2;
    for (int32_t k = 0; k < 3; k++) {
        out[k] = lerpf(hips_fine[i][k], hips_fine[i + 1][k], at - (float)i);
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
    hips_at(up_m, m);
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

Vec3 hero_hakama_beside_hips(const BodyAxes *axes, Vec3 pelvis, Vec3 at) {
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

/* Square to the cloth at a column of a row, out of it if `down` leads down. Gathered cloth has no
 * side to which anything could stand, it would flip over from step to step: there it is short. */
static Vec3 stands_out(const Vec3 *row, int32_t col, Vec3 down) {
    const Vec3 across =
        vec3_sub(row[(col + 5) % SKIRT_COLS], row[(col + SKIRT_COLS - 5) % SKIRT_COLS]);
    const Vec3 out = vec3_cross(vec3_norm(down), across);
    return vec3_scale(vec3_norm(out), shape_smooth(GATHERED_M, SPREAD_M, vec3_len(out)));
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
            const Vec3 out = stands_out(here, col, vec3_sub(below[col], above[col]));
            /* the box in front sinks into the fold between her legs */
            const bool is_box = col <= SEAM_COLS || col >= SKIRT_COLS - SEAM_COLS;
            const float sinks = is_box ? shape_smooth(0.25f, 0.5f, down) : 0;
            const float out_m =
                deep_m * lerpf(pleat_out[col], -1, sinks) + PLEAT_SOFT_M * down * soft_out[col];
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
        const Vec3 in = stands_out(edge, col, up);
        const Vec3 inside = vec3_add(edge[col], vec3_scale(in, 1.15f * PLEAT_HEM_M));
        for (int32_t i = 0; i < SKIRT_LINING_ROWS; i++) {
            points[col + (SKIRT_ROWS + i) * SKIRT_COLS] =
                vec3_add(inside, vec3_scale(up, LINING_UP_M * (float)i));
        }
    }
}
