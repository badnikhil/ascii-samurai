#include "view.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include "sim.h"
#include "view_side.h"
#include "view_topdown.h"

#define CAMERA_SMOOTHING_PER_S 5.0f
#define FIGURE_MIN_CELLS 3
#define SIGHT_ROUNDS 3 /* more rounds save hardly a row */

static const View VIEWS[VIEW_KIND_COUNT] = {
    [VIEW_TOPDOWN] = { "topdown", view_topdown_frame, view_topdown_draw },
    [VIEW_SIDE] = { "side", view_side_frame, view_side_draw },
};
static const Rgb FIGURE_EDGE = { 235, 60, 60 };
static const Rgb FIGURE_FILL = { 235, 235, 240 };

typedef struct { /* inclusive, in cells */
    int32_t left, top, right, bottom;
} CellRect;

static void resolve_row(Grid world, Grid fine, int32_t row);
static inline void clear_hidden_fine_cells(Grid fine, CellPos first, float limit_m);
static inline void clear_cell(Grid g, int32_t i);
static HeightRange heights_within(const Terrain *t, WorldRect rect, HeightRange known);
static CellRect figure_rect(ScreenPos feet, ScreenPos head, float width_cells);

const View *view_of(ViewKind kind) {
    return &VIEWS[kind];
}

bool view_out_init(ViewOut *out, int32_t cols, int32_t rows) {
    *out = (ViewOut){ 0 };
    if (!grid_init_with_depth(&out->world, cols + 1, rows + 1)) {
        return false;
    }
    if (!grid_init_with_depth(&out->sky, cols + 1, rows + 1)) {
        view_out_free(out);
        return false;
    }
    int32_t fine_cols = out->world.cols * FINE_SCALE, fine_rows = out->world.rows * FINE_SCALE;
    if (!grid_init_with_depth(&out->fine, fine_cols, fine_rows)) {
        view_out_free(out);
        return false;
    }
    out->height_rows = calloc((size_t)HEIGHT_ROWS * (size_t)out->world.cols, sizeof(float));
    out->top_rows = calloc((size_t)out->world.cols, sizeof(int32_t));
    out->x_cells = calloc((size_t)out->world.cols, sizeof(int32_t));
    if (!out->height_rows || !out->top_rows || !out->x_cells) {
        fprintf(stderr, "view: cannot allocate the ground pass scratch\n");
        view_out_free(out);
        return false;
    }
    return true;
}

void view_out_free(ViewOut *out) {
    grid_free(&out->world);
    grid_free(&out->fine);
    grid_free(&out->sky);
    free(out->height_rows);
    free(out->top_rows);
    free(out->x_cells);
    out->height_rows = NULL;
    out->top_rows = NULL;
    out->x_cells = NULL;
}

/* the horizontal half is the same in every view; the table row adds the vertical half */
ViewFrame view_frame_make(ViewKind kind, const ViewScene *scene, const Grid *world_grid) {
    ViewFrame f = { .alpha = scene->alpha,
                    .focus = scene->focus,
                    .cols = world_grid->cols,
                    .rows = world_grid->rows };
    f.cpm = scene->camera->cells_per_metre;
    f.rpm = f.cpm / CELL_ASPECT;
    f.m_per_col = 1 / f.cpm;
    f.focus_ground_m = terrain_height(&scene->sim->terrain, scene->focus.x, scene->focus.y);
    Vec3 look_at = camera_at(scene->camera, scene->alpha);
    GridSnap col = grid_snap(look_at.x * f.cpm);
    f.origin_col = col.cell - f.cols / 2;
    f.scroll.x = col.scroll;
    f.origin.x = (float)f.origin_col * f.m_per_col;
    VIEWS[kind].frame(&f, look_at);
    f.z_per_row_m = 1 / (f.row_per_z_m - f.row_per_y_m * f.depth_per_z_m);
    return f;
}

void view_draw(ViewKind kind, const ViewScene *scene, ViewOut *out) {
    ViewFrame frame = view_frame_make(kind, scene, &out->world);
    out->scroll = frame.scroll;
    grid_clear(&out->world);
    grid_clear(&out->fine);
    grid_clear(&out->sky);
    VIEWS[kind].draw(scene, &frame, out);
    view_resolve_occlusion(out);
}

void view_resolve_occlusion(ViewOut *out) {
    for (int32_t row = 0; row < out->world.rows; row++) {
        resolve_row(out->world, out->fine, row);
    }
}

/* PERF: the grids come by value so their plane pointers stay in registers (a Cell store is a
 * byte store, after which a pointer read through Grid * must be reloaded). What most cells need,
 * nothing, is found out by arithmetic and one branch, whatever mixture of ink and gaps lies over
 * them: 0.27 -> 0.02 ms on top of a bare picture for a meadow, 0.02 ms more for the bare one. */
static void resolve_row(Grid world, Grid fine, int32_t row) {
    const float *upper = fine.depth_m + row * FINE_SCALE * fine.cols, *lower = upper + fine.cols;
    for (int32_t col = 0; col < world.cols; col++) {
        const int32_t i = col + row * world.cols, at = col * FINE_SCALE;
        const float limit_m = world.depth_m[i] + DEPTH_EPSILON_M;
        const float over[] = { upper[at], upper[at + 1], lower[at], lower[at + 1] };
        int32_t farther = 0, empty = 0;
        for (int32_t k = 0; k < FINE_SCALE * FINE_SCALE; k++) {
            farther += over[k] > limit_m;
            empty += over[k] >= DEPTH_FAR_M;
        }
        if (farther > 0) { /* a gap or a hidden cell: they do not cover the world cell */
            if (farther > empty) {
                clear_hidden_fine_cells(fine, (CellPos){ at, row * FINE_SCALE }, limit_m);
            }
            continue;
        }
        const uint8_t glyph = world.cells[i].glyph;
        /* a fill is no ink but what shows between the strokes of the figures in front of it */
        if (glyph != GLYPH_NONE && glyph != GLYPH_FILL) {
            clear_cell(world, i);
        }
    }
}

/* of the FINE_SCALE x FINE_SCALE fine cells over one world cell */
static inline void clear_hidden_fine_cells(Grid fine, CellPos first, float limit_m) {
    for (int32_t row = first.row; row < first.row + FINE_SCALE; row++) {
        int32_t row_start = first.col + row * fine.cols;
        for (int32_t i = row_start; i < row_start + FINE_SCALE; i++) {
            if (fine.depth_m[i] > limit_m && fine.cells[i].glyph != GLYPH_NONE) {
                clear_cell(fine, i);
            }
        }
    }
}

static inline void clear_cell(Grid g, int32_t i) {
    g.cells[i] = (Cell){ 0 };
    g.depth_m[i] = DEPTH_FAR_M;
    g.flags[i] &= CELL_SOLID; /* what filled the cell still stands behind the thing in front */
}

WorldRect view_world_rect(const ViewFrame *f, float z_min_m, float z_max_m) {
    WorldRect r = { f->origin.x, f->slab_near_y_m, f->origin.x + (float)f->cols * f->m_per_col,
                    f->slab_far_y_m };
    if (f->row_per_y_m > 0) { /* looking down on the ground: the grid's rows bound y */
        float bottom_rows = (f->origin.z - z_max_m) * f->row_per_z_m - (float)f->rows;
        float top_rows = (f->origin.z - z_min_m) * f->row_per_z_m;
        r.y0 = fmaxf(r.y0, f->origin.y + bottom_rows / f->row_per_y_m);
        r.y1 = fminf(r.y1, f->origin.y + top_rows / f->row_per_y_m);
    }
    return r;
}

/* A height range says which posts can be on the picture, and those posts have a narrower range, so
 * a few rounds close in on it. PERF: without it the ridge costs every frame its height in extra
 * rows, wherever she stands. */
HeightRange view_heights_in_sight(const Terrain *t, const ViewFrame *f, float standing_m) {
    HeightRange range = { fmaxf(t->min_height_m, t->sea_level_m),
                          fmaxf(t->max_height_m, t->sea_level_m) };
    for (int32_t round = 0; round < SIGHT_ROUNDS; round++) {
        range = heights_within(t, view_world_rect(f, range.lowest_m, range.highest_m + standing_m),
                               range);
    }
    return range;
}

/* of the posts in and around `rect`; `known` holds for all of them already */
static HeightRange heights_within(const Terrain *t, WorldRect rect, HeightRange known) {
    /* one post more on every side, for the samples between posts */
    int32_t x0 = (int32_t)terrain_clamp(rect.x0 - 1, t->last_x_m);
    int32_t y0 = (int32_t)terrain_clamp(rect.y0 - 1, t->last_y_m);
    int32_t x1 = (int32_t)terrain_clamp(rect.x1 + 1, t->last_x_m) + 1;
    int32_t y1 = (int32_t)terrain_clamp(rect.y1 + 1, t->last_y_m) + 1;
    if (x0 == 0 && y0 == 0 && x1 == t->posts_x - 1 && y1 == t->posts_y - 1) {
        return known; /* the map: a look at a million posts would cost more than it saves */
    }
    float lowest_m = known.highest_m, highest_m = known.lowest_m;
    for (int32_t y = y0; y <= y1; y++) {
        const float *row = t->height + (ptrdiff_t)y * t->posts_x;
        for (int32_t x = x0; x <= x1; x++) {
            lowest_m = row[x] < lowest_m ? row[x] : lowest_m;
            highest_m = row[x] > highest_m ? row[x] : highest_m;
        }
    }
    return (HeightRange){ fmaxf(lowest_m, known.lowest_m), fminf(highest_m, known.highest_m) };
}

void camera_follow(Camera *c, Vec3 target, float dt_s) {
    float k = 1 - expf(-CAMERA_SMOOTHING_PER_S * dt_s);
    c->prev_look_at = c->look_at;
    c->look_at = vec3_lerp(c->look_at, target, k);
}

Vec3 camera_at(const Camera *c, float alpha) {
    return vec3_lerp(c->prev_look_at, c->look_at, alpha);
}

Vec3 entity_at(const Entity *e, float alpha) {
    return vec3_lerp(e->prev, e->pos, alpha);
}

/* Its depth is the box's centre line: the feet's at the bottom row, nearer towards the head in
 * the view that looks down, the same on every row in the side view. */
void draw_figure_box(Grid *fine, const ViewFrame *frame, FigureBox box) {
    Vec3 top_of_head = { box.feet.x, box.feet.y, box.feet.z + box.height_m };
    ScreenPos feet = view_project(frame, box.feet), head = view_project(frame, top_of_head);
    CellRect r = figure_rect(feet, head, box.radius_m * 2 * frame->cpm);
    float rows_tall = (feet.row - head.row) * FINE_SCALE;
    float depth_per_row_m = rows_tall > 0 ? (feet.depth_m - head.depth_m) / rows_tall : 0;
    bool ghost = (box.flags & CELL_GHOST) != 0;
    uint8_t flags = ghost ? box.flags : box.flags | CELL_SOLID;
    FlaggedCell edge = { cell_of('#', rgb_scaled(FIGURE_EDGE, box.brightness)), flags };
    FlaggedCell fill = { cell_of('@', rgb_scaled(FIGURE_FILL, box.brightness)), flags };
    for (int32_t row = r.top; row <= r.bottom; row++) {
        float rows_above_feet = feet.row * FINE_SCALE - ((float)row + 0.5f);
        float depth_m = feet.depth_m - fmaxf(rows_above_feet, 0) * depth_per_row_m;
        for (int32_t col = r.left; col <= r.right; col++) {
            CellPos at = { col, row };
            if (ghost && !view_ghost_keeps(at)) {
                continue;
            }
            bool on_edge = col == r.left || col == r.right || row == r.top || row == r.bottom;
            grid_put_flagged(fine, at, depth_m, on_edge ? edge : fill);
        }
    }
}

/* fine cells: centred on the feet, at least FIGURE_MIN_CELLS each way */
static CellRect figure_rect(ScreenPos feet, ScreenPos head, float width_cells) {
    int32_t w = (int32_t)ceilf(width_cells * FINE_SCALE);
    int32_t h = (int32_t)ceilf((feet.row - head.row) * FINE_SCALE);
    w = w < FIGURE_MIN_CELLS ? FIGURE_MIN_CELLS : w;
    h = h < FIGURE_MIN_CELLS ? FIGURE_MIN_CELLS : h;
    int32_t left = floor_to_i32(feet.col * FINE_SCALE) - w / 2;
    int32_t bottom = floor_to_i32(feet.row * FINE_SCALE);
    return (CellRect){ left, bottom - h + 1, left + w - 1, bottom };
}
