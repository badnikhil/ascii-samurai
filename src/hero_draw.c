#include "hero_draw.h"

#include <math.h>

/* Every part is a chain of balls or of ovals close enough together to look like one smooth body. */
#define BALL_SPACING_CELLS 1.0f
#define BALL_SPACING_RADII                                                                   \
    0.4f                    /* a ripple of 2 % of the radius; matters when she is seen close \
                             */
#define MIN_HALF_ROWS 0.55f /* a rod thinner than a row of cells would vanish between two */

/* A fixed light from the upper left, over the viewer's shoulder, so that her shape is read the same
 * wherever she stands; how bright the scene is comes with the glyph pass. */
#define AMBIENT 0.40f
#define DIFFUSE 0.66f
#define RIM_FROM 0.55f /* surfaces turned further away than that darken: it draws the outlines */
#define RIM_DARK 0.45f
#define CREASE_DEPTH_M 0.05f /* beside a part this much nearer, what is behind lies in shade */
#define FIGURE_REACH_M 1.25f /* no part of her is further from her hips on the screen */
#define CREASE_DARK 0.62f
#define FAR_DARK_PER_M 1.1f /* the arm and leg on the far side */
#define FAR_DARK_MOST 0.38f

/* The side view cuts the ground at the line she walks on, and earth nearer than a part of her hides
 * it: without this the foot behind that line would vanish in the ground it stands on. */
#define SIDE_DEPTH_SHARE 0.2f

static const Rgb SKIN = { 228, 160, 122 };
static const Rgb HAIR = { 54, 42, 58 };
static const Rgb SHIRT = { 236, 230, 218 };
static const Rgb LEGGINGS = { 74, 88, 180 };
static const Rgb SASH = { 224, 52, 56 };
static const Rgb SHOES = { 128, 92, 72 };
static const Rgb SHEATH = { 122, 44, 52 };
static const Rgb HILT = { 92, 96, 128 };
static const Rgb BONE = { 240, 236, 214 };

/* One oval cross-section of the trunk: how far up the part it belongs to, half widths, how far
 * forward its middle lies. */
typedef struct {
    float up_m, half_left_m, half_fwd_m, fwd_m;
} TrunkOval;

/* up from the hip joints, turning with the pelvis */
static const TrunkOval PELVIS_OVALS[] = {
    { -0.06f, 0.135f, 0.090f, -0.005f }, { -0.02f, 0.166f, 0.108f, -0.014f },
    { 0.03f, 0.170f, 0.112f, -0.016f },  { 0.09f, 0.152f, 0.100f, -0.010f },
    { 0.16f, 0.118f, 0.080f, 0.000f },   { 0.21f, 0.105f, 0.076f, 0.004f },
};
/* up from the waist, turning with the chest */
static const TrunkOval CHEST_OVALS[] = {
    { -0.05f, 0.106f, 0.076f, 0.004f }, { 0.02f, 0.112f, 0.080f, 0.006f },
    { 0.09f, 0.124f, 0.088f, 0.008f },  { 0.16f, 0.128f, 0.088f, 0.004f },
    { 0.21f, 0.098f, 0.070f, 0.000f },  { 0.25f, 0.055f, 0.050f, -0.004f },
};
#define OVAL_HALF_UP_M 0.045f
#define COUNT(array) ((int32_t)(sizeof(array) / sizeof((array)[0])))

typedef struct { /* half lengths along the axes it is turned with */
    Vec3 centre, half;
    const BodyAxes *axes;
    Rgb colour;
} Oval;

typedef struct { /* an oval's axes, each divided by the half length along it */
    Vec3 fwd, left, up;
} Squeeze;

typedef struct {            /* what every part needs */
    const ViewFrame *frame; /* her own: view_hero_frame */
    Grid *grid;
    Vec3 per_col, per_row, per_depth; /* world metres per cell and per metre of depth */
    float cols_per_m, rows_per_m;     /* the most cells a metre covers on the screen */
    float metres_per_depth;
    float ball_spacing_m, min_radius_m;
    float middle_depth_m;
    float depth_share; /* of a part's distance from the focus goes into the grid's depth */
} Canvas;

typedef struct {
    Vec3 joint[JOINT_COUNT];
    BodyAxes pelvis, chest, head;
} Pose;

typedef struct {
    float from_m, to_m; /* radius at each end */
    Rgb colour;
} Rod;

static Canvas canvas_make(const Pose *pose, const ViewFrame *hers, Grid *grid);
static Pose pose_between_steps(const HeroGait *gait, float alpha);
static void draw_trunk(const Canvas *canvas, const Pose *pose);
static void draw_ovals(const Canvas *canvas, const TrunkOval *ovals, int32_t count, Oval base);
static void draw_curves(const Canvas *canvas, const Pose *pose);
static void draw_head(const Canvas *canvas, const Pose *pose);
static void draw_leg(const Canvas *canvas, const Pose *pose, int32_t side);
static void draw_arm(const Canvas *canvas, const Pose *pose, int32_t side);
static void draw_sword(const Canvas *canvas, const Pose *pose);
static void draw_rod(const Canvas *canvas, Vec3 from, Vec3 to, Rod rod);
static void draw_oval(const Canvas *canvas, const Oval *oval);
static inline Vec3 squeezed(const Squeeze *s, Vec3 v);
static inline Vec3 stretched_normal(const Squeeze *s, Vec3 n);
static inline int32_t clip_first(float cell);
static inline int32_t clip_last(float cell, int32_t count);
static float light_on(const Canvas *canvas, Vec3 normal, float depth_m);
static void shade_creases(const Canvas *canvas, Vec3 pelvis);
static void draw_bones(const Canvas *canvas, const Pose *pose);
static BodyAxes axes_from(Vec3 to_left, Vec3 up);

static const BodyAxes WORLD_AXES = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } };
static const Vec3 TO_LIGHT = { -0.45f, -0.55f, 0.70f }; /* a unit vector, nearly */

void hero_draw(const HeroGait *gait, const ViewFrame *hers, Grid *grid) {
    const Pose pose = pose_between_steps(gait, hers->alpha);
    const Canvas canvas = canvas_make(&pose, hers, grid);
    draw_trunk(&canvas, &pose);
    draw_head(&canvas, &pose);
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        draw_leg(&canvas, &pose, side);
        draw_arm(&canvas, &pose, side);
    }
    draw_sword(&canvas, &pose);
    shade_creases(&canvas, pose.joint[JOINT_PELVIS]);
}

void hero_draw_bones(const HeroGait *gait, const ViewFrame *hers, Grid *grid) {
    const Pose pose = pose_between_steps(gait, hers->alpha);
    const Canvas canvas = canvas_make(&pose, hers, grid);
    draw_bones(&canvas, &pose);
}

/* The axes come from the joints, so they lie between two steps as those do; only the head has none
 * to show where it faces, and turns slowly enough not to need it. */
static Pose pose_between_steps(const HeroGait *gait, float alpha) {
    Pose pose;
    for (int32_t i = 0; i < JOINT_COUNT; i++) {
        pose.joint[i] = skeleton_joint_at(&gait->body, (Joint)i, alpha);
    }
    const Vec3 *j = pose.joint;
    pose.pelvis = axes_from(vec3_sub(j[JOINT_HIP + SIDE_LEFT], j[JOINT_HIP + SIDE_RIGHT]),
                            vec3_sub(j[JOINT_WAIST], j[JOINT_PELVIS]));
    pose.chest = axes_from(vec3_sub(j[JOINT_SHOULDER + SIDE_LEFT], j[JOINT_SHOULDER + SIDE_RIGHT]),
                           vec3_sub(j[JOINT_NECK], j[JOINT_WAIST]));
    pose.head = gait->body.head;
    return pose;
}

static BodyAxes axes_from(Vec3 to_left, Vec3 up) {
    Vec3 left = vec3_norm(to_left);
    Vec3 fwd = vec3_norm(vec3_cross(left, up));
    return (BodyAxes){ fwd, left, vec3_cross(fwd, left) };
}

static Canvas canvas_make(const Pose *pose, const ViewFrame *hers, Grid *grid) {
    Canvas canvas = { .frame = hers, .grid = grid };
    const float cell = 1.0f / FINE_SCALE;
    const Vec3 corner = view_unproject(hers, (ScreenPos){ 0, 0, 0 });
    canvas.per_col = vec3_sub(view_unproject(hers, (ScreenPos){ cell, 0, 0 }), corner);
    canvas.per_row = vec3_sub(view_unproject(hers, (ScreenPos){ 0, cell, 0 }), corner);
    canvas.per_depth = vec3_sub(view_unproject(hers, (ScreenPos){ 0, 0, 1 }), corner);
    canvas.metres_per_depth = vec3_len(canvas.per_depth);
    canvas.cols_per_m = hers->cpm * FINE_SCALE;
    canvas.rows_per_m = FINE_SCALE * vec2_len((Vec2){ hers->row_per_y_m, hers->row_per_z_m });
    canvas.ball_spacing_m = BALL_SPACING_CELLS * hers->m_per_col * cell;
    canvas.min_radius_m = MIN_HALF_ROWS * cell / hers->rpm;
    canvas.middle_depth_m = view_project(hers, pose->joint[JOINT_PELVIS]).depth_m;
    canvas.depth_share = hers->row_per_y_m == 0 ? SIDE_DEPTH_SHARE : 1;
    return canvas;
}

static void draw_trunk(const Canvas *canvas, const Pose *pose) {
    Oval hips = { .centre = pose->joint[JOINT_PELVIS], .axes = &pose->pelvis, .colour = LEGGINGS };
    Oval chest = { .centre = pose->joint[JOINT_WAIST], .axes = &pose->chest, .colour = SHIRT };
    draw_ovals(canvas, PELVIS_OVALS, COUNT(PELVIS_OVALS), hips);
    draw_ovals(canvas, CHEST_OVALS, COUNT(CHEST_OVALS), chest);
    draw_curves(canvas, pose);
}

/* from oval to oval, blended, like slices one above the other */
static void draw_ovals(const Canvas *canvas, const TrunkOval *ovals, int32_t count, Oval base) {
    const Vec3 foot = base.centre;
    const float spacing_m = fmaxf(canvas->ball_spacing_m, BALL_SPACING_RADII * OVAL_HALF_UP_M);
    for (int32_t i = 0; i + 1 < count; i++) {
        const TrunkOval a = ovals[i], b = ovals[i + 1];
        const int32_t slices = 1 + (int32_t)((b.up_m - a.up_m) / spacing_m);
        for (int32_t k = 0; k <= slices; k++) {
            const float t = (float)k / (float)slices;
            const Vec3 at = { lerpf(a.fwd_m, b.fwd_m, t), 0, lerpf(a.up_m, b.up_m, t) };
            base.centre = vec3_add(foot, body_axes_vector(base.axes, at));
            base.half = (Vec3){ lerpf(a.half_fwd_m, b.half_fwd_m, t),
                                lerpf(a.half_left_m, b.half_left_m, t), OVAL_HALF_UP_M };
            draw_oval(canvas, &base);
        }
    }
}

/* bust, seat and the sash */
static void draw_curves(const Canvas *canvas, const Pose *pose) {
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        const float out = side_sign(side);
        Oval bust = { .half = { 0.058f, 0.060f, 0.060f }, .axes = &pose->chest, .colour = SHIRT };
        bust.centre =
            vec3_add(pose->joint[JOINT_WAIST],
                     body_axes_vector(&pose->chest, (Vec3){ 0.066f, out * 0.058f, 0.115f }));
        draw_oval(canvas, &bust);
        Oval seat = { .half = { 0.085f, 0.085f, 0.085f },
                      .axes = &pose->pelvis,
                      .colour = LEGGINGS };
        seat.centre =
            vec3_add(pose->joint[JOINT_PELVIS],
                     body_axes_vector(&pose->pelvis, (Vec3){ -0.045f, out * 0.070f, -0.01f }));
        draw_oval(canvas, &seat);
    }
    Oval sash = { .half = { 0.094f, 0.120f, 0.055f }, .axes = &pose->pelvis, .colour = SASH };
    sash.centre = vec3_add(pose->joint[JOINT_PELVIS],
                           body_axes_vector(&pose->pelvis, (Vec3){ 0, 0, 0.175f }));
    draw_oval(canvas, &sash);
}

static void draw_head(const Canvas *canvas, const Pose *pose) {
    const BodyAxes *head = &pose->head;
    const Vec3 middle = pose->joint[JOINT_HEAD];
    draw_rod(canvas, pose->joint[JOINT_NECK], middle, (Rod){ 0.044f, 0.042f, SKIN });
    Oval face = { .half = { 0.086f, 0.060f, 0.104f }, .axes = head, .colour = SKIN };
    face.centre = vec3_add(middle, body_axes_vector(head, (Vec3){ 0.018f, 0, -0.012f }));
    draw_oval(canvas, &face);
    Oval hair = { .half = { 0.090f, 0.094f, 0.112f }, .axes = head, .colour = HAIR };
    hair.centre = vec3_add(middle, body_axes_vector(head, (Vec3){ -0.030f, 0, 0.006f }));
    draw_oval(canvas, &hair);

    static const Vec3 PONYTAIL[] = { { -0.095f, 0, 0.055f },
                                     { -0.150f, 0, 0.030f },
                                     { -0.175f, 0, -0.080f },
                                     { -0.170f, 0, -0.220f },
                                     { -0.150f, 0, -0.350f } };
    static const float PONYTAIL_RADIUS_M[] = { 0.026f, 0.036f, 0.040f, 0.032f, 0.012f };
    for (int32_t i = 0; i + 1 < COUNT(PONYTAIL); i++) {
        draw_rod(canvas, vec3_add(middle, body_axes_vector(head, PONYTAIL[i])),
                 vec3_add(middle, body_axes_vector(head, PONYTAIL[i + 1])),
                 (Rod){ PONYTAIL_RADIUS_M[i], PONYTAIL_RADIUS_M[i + 1], HAIR });
    }
    Oval ribbon = { .half = { 0.030f, 0.045f, 0.036f }, .axes = head, .colour = SASH };
    ribbon.centre = vec3_add(middle, body_axes_vector(head, (Vec3){ -0.118f, 0, 0.055f }));
    draw_oval(canvas, &ribbon);
}

static void draw_leg(const Canvas *canvas, const Pose *pose, int32_t side) {
    const Vec3 hip = pose->joint[joint_of(JOINT_HIP, side)];
    const Vec3 knee = pose->joint[joint_of(JOINT_KNEE, side)];
    const Vec3 ankle = pose->joint[joint_of(JOINT_ANKLE, side)];
    const Vec3 ball = pose->joint[joint_of(JOINT_BALL, side)];
    draw_rod(canvas, hip, knee, (Rod){ 0.088f, 0.052f, LEGGINGS });
    /* the calf lies behind the bone and is fullest in its upper third */
    const Vec3 fwd = pose->pelvis.fwd;
    const Vec3 calf = vec3_add(vec3_lerp(knee, ankle, 0.3f), vec3_scale(fwd, -0.014f));
    draw_rod(canvas, knee, calf, (Rod){ 0.050f, 0.054f, LEGGINGS });
    draw_rod(canvas, calf, ankle, (Rod){ 0.054f, 0.034f, LEGGINGS });
    /* the sole's middle line lies above the ball joint, which is on the ground */
    const Vec3 along = vec3_scale(vec3_sub(ball, ankle), 1);
    const Vec3 toe = vec3_add(ball, (Vec3){ 0, 0, 0.026f });
    const Vec3 tip = vec3_add(toe, vec3_scale((Vec3){ along.x, along.y, 0 }, 0.4f));
    draw_rod(canvas, ankle, toe, (Rod){ 0.040f, 0.032f, SHOES });
    draw_rod(canvas, toe, tip, (Rod){ 0.032f, 0.024f, SHOES });
}

static void draw_arm(const Canvas *canvas, const Pose *pose, int32_t side) {
    const Vec3 shoulder = pose->joint[joint_of(JOINT_SHOULDER, side)];
    const Vec3 elbow = pose->joint[joint_of(JOINT_ELBOW, side)];
    const Vec3 wrist = pose->joint[joint_of(JOINT_WRIST, side)];
    const Vec3 hand = pose->joint[joint_of(JOINT_HAND, side)];
    draw_rod(canvas, pose->joint[JOINT_NECK], shoulder, (Rod){ 0.036f, 0.038f, SHIRT });
    draw_rod(canvas, shoulder, elbow, (Rod){ 0.042f, 0.036f, SHIRT });
    draw_rod(canvas, elbow, wrist, (Rod){ 0.036f, 0.027f, SKIN });
    draw_rod(canvas, wrist, vec3_lerp(wrist, hand, 0.75f), (Rod){ 0.030f, 0.024f, SKIN });
}

/* in the sash at her left hip, the hilt forward and up */
static void draw_sword(const Canvas *canvas, const Pose *pose) {
    static const Vec3 POMMEL = { 0.28f, 0.100f, 0.340f }, GUARD = { 0.10f, 0.150f, 0.185f },
                      TIP = { -0.45f, 0.235f, -0.250f };
    const Vec3 hips = pose->joint[JOINT_PELVIS];
    const Vec3 pommel = vec3_add(hips, body_axes_vector(&pose->pelvis, POMMEL));
    const Vec3 guard = vec3_add(hips, body_axes_vector(&pose->pelvis, GUARD));
    const Vec3 tip = vec3_add(hips, body_axes_vector(&pose->pelvis, TIP));
    draw_rod(canvas, guard, tip, (Rod){ 0.020f, 0.014f, SHEATH });
    draw_rod(canvas, pommel, guard, (Rod){ 0.018f, 0.018f, HILT });
}

static void draw_bones(const Canvas *canvas, const Pose *pose) {
    static const Joint TRUNK[][2] = { { JOINT_PELVIS, JOINT_WAIST },
                                      { JOINT_WAIST, JOINT_NECK },
                                      { JOINT_NECK, JOINT_HEAD } };
    static const Joint LIMB[][2] = { { JOINT_SHOULDER, JOINT_ELBOW }, { JOINT_ELBOW, JOINT_WRIST },
                                     { JOINT_WRIST, JOINT_HAND },     { JOINT_HIP, JOINT_KNEE },
                                     { JOINT_KNEE, JOINT_ANKLE },     { JOINT_ANKLE, JOINT_BALL } };
    const Rod bone = { 0, 0, BONE };
    for (int32_t i = 0; i < COUNT(TRUNK); i++) {
        draw_rod(canvas, pose->joint[TRUNK[i][0]], pose->joint[TRUNK[i][1]], bone);
    }
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        const Rod limb = { 0, 0, side == SIDE_LEFT ? SASH : LEGGINGS };
        for (int32_t i = 0; i < COUNT(LIMB); i++) {
            draw_rod(canvas, pose->joint[joint_of(LIMB[i][0], side)],
                     pose->joint[joint_of(LIMB[i][1], side)], limb);
        }
        draw_rod(canvas, pose->joint[JOINT_PELVIS], pose->joint[joint_of(JOINT_HIP, side)], bone);
        draw_rod(canvas, pose->joint[JOINT_NECK], pose->joint[joint_of(JOINT_SHOULDER, side)],
                 bone);
    }
}

static void draw_rod(const Canvas *canvas, Vec3 from, Vec3 to, Rod rod) {
    const float length_m = vec3_len(vec3_sub(to, from));
    const float spacing_m =
        fmaxf(canvas->ball_spacing_m, BALL_SPACING_RADII * fminf(rod.from_m, rod.to_m));
    const int32_t gaps = 1 + (int32_t)(length_m / spacing_m);
    Oval ball = { .axes = &WORLD_AXES, .colour = rod.colour };
    for (int32_t i = 0; i <= gaps; i++) {
        const float t = (float)i / (float)gaps;
        const float radius_m = fmaxf(lerpf(rod.from_m, rod.to_m, t), canvas->min_radius_m);
        ball.centre = vec3_lerp(from, to, t);
        ball.half = (Vec3){ radius_m, radius_m, radius_m };
        draw_oval(canvas, &ball);
    }
}

/* Measured along its own axes in half lengths an oval is a ball of radius 1, and the line of sight
 * through a cell is still a line, q + t * sight: where it enters the ball is the surface. */
static void draw_oval(const Canvas *canvas, const Oval *oval) {
    const ViewFrame *f = canvas->frame;
    const Grid *g = canvas->grid;
    const Squeeze squeeze = { vec3_scale(oval->axes->fwd, 1 / oval->half.x),
                              vec3_scale(oval->axes->left, 1 / oval->half.y),
                              vec3_scale(oval->axes->up, 1 / oval->half.z) };
    const ScreenPos middle = view_project(f, oval->centre);
    const float reach_m = fmaxf(fmaxf(oval->half.x, oval->half.y), oval->half.z);
    const float col0 = middle.col * FINE_SCALE, row0 = middle.row * FINE_SCALE;
    const float cols = reach_m * canvas->cols_per_m, rows = reach_m * canvas->rows_per_m;
    const int32_t first_col = clip_first(col0 - cols), last_col = clip_last(col0 + cols, g->cols);
    const int32_t first_row = clip_first(row0 - rows), last_row = clip_last(row0 + rows, g->rows);
    const Vec3 sight = squeezed(&squeeze, canvas->per_depth);
    const Vec3 per_col = squeezed(&squeeze, canvas->per_col);
    const Vec3 per_row = squeezed(&squeeze, canvas->per_row);
    const float sight_sq = vec3_dot(sight, sight);
    for (int32_t row = first_row; row <= last_row; row++) {
        const Vec3 q_row = vec3_scale(per_row, (float)row + 0.5f - row0);
        for (int32_t col = first_col; col <= last_col; col++) {
            const Vec3 q = vec3_add(q_row, vec3_scale(per_col, (float)col + 0.5f - col0));
            const float half_b = vec3_dot(q, sight);
            const float inside = half_b * half_b - sight_sq * (vec3_dot(q, q) - 1);
            if (inside < 0) {
                continue;
            }
            const float t = (-half_b - sqrtf(inside)) / sight_sq;
            const float depth_m = middle.depth_m + t;
            const float grid_depth_m = f->focus.y + (depth_m - f->focus.y) * canvas->depth_share;
            /* PERF: the parts overlap a lot; asked before the light is worked out */
            if (grid_depth_m >= g->depth_m[col + row * g->cols]) {
                continue;
            }
            const Vec3 normal = stretched_normal(&squeeze, vec3_add(q, vec3_scale(sight, t)));
            const Rgb colour = rgb_scaled(oval->colour, light_on(canvas, normal, depth_m));
            grid_put_flagged(canvas->grid, (CellPos){ col, row }, grid_depth_m,
                             (FlaggedCell){ cell_of('@', colour), CELL_SOLID });
        }
    }
}

static inline Vec3 squeezed(const Squeeze *s, Vec3 v) {
    return (Vec3){ vec3_dot(s->fwd, v), vec3_dot(s->left, v), vec3_dot(s->up, v) };
}

/* straight out of the oval where the ball has the normal n */
static inline Vec3 stretched_normal(const Squeeze *s, Vec3 n) {
    return vec3_norm(vec3_add(vec3_add(vec3_scale(s->fwd, n.x), vec3_scale(s->left, n.y)),
                              vec3_scale(s->up, n.z)));
}

static inline int32_t clip_first(float cell) {
    const int32_t at = floor_to_i32(cell);
    return at < 0 ? 0 : at;
}

static inline int32_t clip_last(float cell, int32_t count) {
    const int32_t at = floor_to_i32(cell);
    return at < count ? at : count - 1;
}

/* 0..1 */
static float light_on(const Canvas *canvas, Vec3 normal, float depth_m) {
    const float facing = -vec3_dot(normal, canvas->per_depth) / canvas->metres_per_depth;
    float light = AMBIENT + DIFFUSE * fmaxf(vec3_dot(normal, TO_LIGHT), 0);
    light *= lerpf(RIM_DARK, 1, fminf(facing / RIM_FROM, 1));
    const float behind_m = (depth_m - canvas->middle_depth_m) * canvas->metres_per_depth;
    light *= 1 - clampf(behind_m * FAR_DARK_PER_M, 0, FAR_DARK_MOST);
    return clampf(light, 0, 1);
}

/* where one part of her passes in front of another the edge needs a line, or arm and trunk run
 * together */
static void shade_creases(const Canvas *canvas, Vec3 pelvis) {
    Grid *g = canvas->grid;
    const ScreenPos middle = view_project(canvas->frame, pelvis);
    const float reach_cells = FIGURE_REACH_M * canvas->frame->cpm * FINE_SCALE;
    const int32_t col = floor_to_i32(middle.col * FINE_SCALE);
    const int32_t row = floor_to_i32(middle.row * FINE_SCALE);
    const int32_t cols = (int32_t)reach_cells, rows = (int32_t)(reach_cells / CELL_ASPECT);
    const float nearer = CREASE_DEPTH_M / canvas->metres_per_depth * canvas->depth_share;
    for (int32_t r = row - rows < 1 ? 1 : row - rows; r <= row + rows && r < g->rows - 1; r++) {
        for (int32_t c = col - cols < 1 ? 1 : col - cols; c <= col + cols && c < g->cols - 1; c++) {
            const int32_t i = c + r * g->cols;
            const float *depth = g->depth_m;
            if (depth[i] >= DEPTH_FAR_M) {
                continue;
            }
            const float nearest = fminf(fminf(depth[i - 1], depth[i + 1]),
                                        fminf(depth[i - g->cols], depth[i + g->cols]));
            if (nearest < depth[i] - nearer) {
                const Cell cell = g->cells[i];
                g->cells[i] = cell_glyph(cell.glyph,
                                         rgb_scaled((Rgb){ cell.r, cell.g, cell.b }, CREASE_DARK));
            }
        }
    }
}
