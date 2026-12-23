#include "hero_draw.h"

#include <math.h>

#include "hero_body.h"
#include "hero_sword_draw.h"

/* Every part is a chain of balls or of ovals close enough together to look like one smooth body: a
 * cell apart, or seen close BALL_SPACING_RADII, which leaves a ripple of 2 % of the radius. */
#define BALL_SPACING_CELLS 1.0f
#define BALL_SPACING_RADII 0.4f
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

static const Rgb STUFF_COLOURS[STUFF_COUNT] = {
    [STUFF_SKIN] = { 228, 160, 122 },   [STUFF_SHIRT] = { 236, 230, 218 },
    [STUFF_SLEEVE] = { 204, 199, 196 }, /* a shade darker, or arm and trunk run together */
    [STUFF_LEGGINGS] = { 74, 88, 180 }, [STUFF_SHOE] = { 128, 92, 72 },
    [STUFF_HAIR] = { 54, 42, 58 },      [STUFF_TAIL] = { 54, 42, 58 },
    [STUFF_SASH] = { 224, 52, 56 },     [STUFF_SHEATH] = { 122, 44, 52 },
    [STUFF_HILT] = { 92, 96, 128 },     [STUFF_GUARD] = { 214, 170, 84 },
    [STUFF_BLADE] = { 232, 242, 255 },
};
static const Rgb BONE = { 240, 236, 214 };
static const Rgb LEFT_BONE = { 224, 52, 56 };
static const Rgb RIGHT_BONE = { 74, 88, 180 };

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
    float middle_depth_m, far_dark_most;
    float depth_share; /* of a part's distance from the focus goes into the grid's depth */
} Canvas;

typedef struct {
    float from_m, to_m; /* radius at each end */
    Rgb colour;
} Rod;

static Canvas canvas_make(const BodyPose *pose, const ViewFrame *hers, Grid *grid);
static void draw_stack(const Canvas *canvas, const BodyPose *pose, const BodyStack *stack);
static void draw_ovals(const Canvas *canvas, const BodyPose *pose);
static void draw_rods(const Canvas *canvas, const BodyPose *pose);
static void draw_sword(const Canvas *canvas, const HeroSword *sword);
static void draw_bones(const Canvas *canvas, const BodyPose *pose);
static void draw_rod(const Canvas *canvas, Vec3 from, Vec3 to, Rod rod);
static void draw_oval(const Canvas *canvas, const Oval *oval);
static inline Vec3 squeezed(const Squeeze *s, Vec3 v);
static inline Vec3 stretched_normal(const Squeeze *s, Vec3 n);
static inline int32_t clip_first(float cell);
static inline int32_t clip_last(float cell, int32_t count);
static float light_on(const Canvas *canvas, Vec3 normal, float depth_m);
static void shade_creases(const Canvas *canvas, Vec3 pelvis);

static const BodyAxes WORLD_AXES = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } };
static const Vec3 TO_LIGHT = { -0.45f, -0.55f, 0.70f }; /* a unit vector, nearly */

void hero_draw(const HeroGait *gait, const HeroSword *sword, const ViewFrame *hers, Grid *grid) {
    const BodyPose pose = body_pose_at(&gait->body, hers->alpha);
    const Canvas canvas = canvas_make(&pose, hers, grid);
    for (int32_t i = 0; i < BODY_STACK_COUNT; i++) {
        draw_stack(&canvas, &pose, &BODY_STACKS[i]);
    }
    draw_ovals(&canvas, &pose);
    draw_rods(&canvas, &pose);
    shade_creases(&canvas, pose.joint[JOINT_PELVIS]);
    draw_sword(&canvas, sword); /* steel stays bright: a dark line would take half of its width */
}

void hero_draw_bones(const HeroGait *gait, const HeroSword *sword, const ViewFrame *hers,
                     Grid *grid) {
    const BodyPose pose = body_pose_at(&gait->body, hers->alpha);
    const Canvas canvas = canvas_make(&pose, hers, grid);
    draw_bones(&canvas, &pose);
    draw_sword(&canvas, sword);
}

static Canvas canvas_make(const BodyPose *pose, const ViewFrame *hers, Grid *grid) {
    Canvas canvas = { .frame = hers, .grid = grid };
    const float cell = 1.0f / HERO_SCALE;
    const Vec3 corner = view_unproject(hers, (ScreenPos){ 0, 0, 0 });
    canvas.per_col = vec3_sub(view_unproject(hers, (ScreenPos){ cell, 0, 0 }), corner);
    canvas.per_row = vec3_sub(view_unproject(hers, (ScreenPos){ 0, cell, 0 }), corner);
    canvas.per_depth = vec3_sub(view_unproject(hers, (ScreenPos){ 0, 0, 1 }), corner);
    canvas.metres_per_depth = vec3_len(canvas.per_depth);
    canvas.cols_per_m = hers->cpm * HERO_SCALE;
    canvas.rows_per_m = HERO_SCALE * vec2_len((Vec2){ hers->row_per_y_m, hers->row_per_z_m });
    canvas.ball_spacing_m = BALL_SPACING_CELLS * hers->m_per_col * cell;
    canvas.min_radius_m = MIN_HALF_ROWS * cell / hers->rpm;
    canvas.middle_depth_m = view_project(hers, pose->joint[JOINT_PELVIS]).depth_m;
    canvas.depth_share = hers->row_per_y_m == 0 ? HERO_SIDE_DEPTH_SHARE : 1;
    canvas.far_dark_most = FAR_DARK_MOST;
    return canvas;
}

/* from slice to slice, blended, one above the other */
static void draw_stack(const Canvas *canvas, const BodyPose *pose, const BodyStack *stack) {
    const BodyAxes *axes = &pose->axes[stack->turn];
    const Vec3 foot = pose->joint[stack->joint];
    const float spacing_m =
        fmaxf(canvas->ball_spacing_m, BALL_SPACING_RADII * BODY_SLICE_HALF_UP_M);
    Oval oval = { .axes = axes, .colour = STUFF_COLOURS[stack->stuff] };
    for (int32_t i = 0; i + 1 < stack->count; i++) {
        const BodySlice a = stack->slices[i], b = stack->slices[i + 1];
        const int32_t steps = 1 + (int32_t)((b.up_m - a.up_m) / spacing_m);
        for (int32_t k = 0; k <= steps; k++) {
            const float t = (float)k / (float)steps;
            const Vec3 at = { lerpf(a.fwd_m, b.fwd_m, t), 0, lerpf(a.up_m, b.up_m, t) };
            oval.centre = vec3_add(foot, body_axes_vector(axes, at));
            oval.half = (Vec3){ lerpf(a.half_fwd_m, b.half_fwd_m, t),
                                lerpf(a.half_left_m, b.half_left_m, t), BODY_SLICE_HALF_UP_M };
            draw_oval(canvas, &oval);
        }
    }
}

static void draw_ovals(const Canvas *canvas, const BodyPose *pose) {
    for (int32_t i = 0; i < BODY_OVAL_COUNT; i++) {
        const BodyOval *part = &BODY_OVALS[i];
        for (int32_t side = 0; side < body_sides(part->twice); side++) {
            const Oval oval = { .centre = body_point(pose, &part->middle, side),
                                .half = part->half,
                                .axes = &pose->axes[part->middle.turn],
                                .colour = STUFF_COLOURS[part->stuff] };
            draw_oval(canvas, &oval);
        }
    }
}

static void draw_rods(const Canvas *canvas, const BodyPose *pose) {
    for (int32_t i = 0; i < BODY_ROD_COUNT; i++) {
        const BodyRod *part = &BODY_RODS[i];
        const Rod rod = { part->radius_a_m, part->radius_b_m, STUFF_COLOURS[part->stuff] };
        for (int32_t side = 0; side < body_sides(part->twice); side++) {
            draw_rod(canvas, body_point(pose, &part->a, side), body_point(pose, &part->b, side),
                     rod);
        }
    }
}

static void draw_sword(const Canvas *canvas, const HeroSword *sword) {
    SwordRod rods[SWORD_RODS];
    const int32_t count = hero_sword_rods(sword, canvas->frame->alpha, rods);
    Canvas steel = *canvas; /* on her far side a darker line would be lost against the sky */
    steel.far_dark_most = 0;
    for (int32_t i = 0; i < count; i++) {
        const SwordRod *part = &rods[i];
        draw_rod(part->stuff == STUFF_BLADE ? &steel : canvas, part->a, part->b,
                 (Rod){ part->radius_m, part->radius_m, STUFF_COLOURS[part->stuff] });
    }
}

#define COUNT(array) ((int32_t)(sizeof(array) / sizeof((array)[0])))
static void draw_bones(const Canvas *canvas, const BodyPose *pose) {
    static const Joint TRUNK[][2] = { { JOINT_PELVIS, JOINT_WAIST },
                                      { JOINT_WAIST, JOINT_NECK },
                                      { JOINT_NECK, JOINT_HEAD } };
    static const Joint LIMB[][2] = { { JOINT_SHOULDER, JOINT_ELBOW }, { JOINT_ELBOW, JOINT_WRIST },
                                     { JOINT_WRIST, JOINT_HAND },     { JOINT_HIP, JOINT_KNEE },
                                     { JOINT_KNEE, JOINT_ANKLE },     { JOINT_ANKLE, JOINT_BALL },
                                     { JOINT_BALL, JOINT_TOE } };
    const Rod bone = { 0, 0, BONE };
    for (int32_t i = 0; i < COUNT(TRUNK); i++) {
        draw_rod(canvas, pose->joint[TRUNK[i][0]], pose->joint[TRUNK[i][1]], bone);
    }
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        const Rod limb = { 0, 0, side == SIDE_LEFT ? LEFT_BONE : RIGHT_BONE };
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
    const float col0 = middle.col * HERO_SCALE, row0 = middle.row * HERO_SCALE;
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
    light *= 1 - clampf(behind_m * FAR_DARK_PER_M, 0, canvas->far_dark_most);
    return clampf(light, 0, 1);
}

/* where one part of her passes in front of another the edge needs a line, or arm and trunk run
 * together */
static void shade_creases(const Canvas *canvas, Vec3 pelvis) {
    Grid *g = canvas->grid;
    const ScreenPos middle = view_project(canvas->frame, pelvis);
    const float reach_cells = FIGURE_REACH_M * canvas->frame->cpm * HERO_SCALE;
    const int32_t col = floor_to_i32(middle.col * HERO_SCALE);
    const int32_t row = floor_to_i32(middle.row * HERO_SCALE);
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
