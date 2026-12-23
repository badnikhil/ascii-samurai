#include "view.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include "view_side.h"
#include "view_topdown.h"

#define CAMERA_SMOOTHING_PER_S 5.0f
#define FIGURE_MIN_CELLS 3

static const View VIEWS[VIEW_KIND_COUNT] = {
    [VIEW_TOPDOWN] = { "topdown", view_topdown_frame, view_topdown_draw },
    [VIEW_SIDE] = { "side", view_side_frame, view_side_draw },
};
static const Rgb FIGURE_EDGE = { 235, 60, 60 };
static const Rgb FIGURE_FILL = { 235, 235, 240 };

static Rgb rgb_scaled(Rgb c, float k);

const View *view_of(ViewKind kind) {
    return &VIEWS[kind];
}

bool view_out_init(ViewOut *out, int32_t cols, int32_t rows) {
    *out = (ViewOut){ 0 };
    if (!grid_init_with_depth(&out->world, cols + 1, rows + 1)) {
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
    VIEWS[kind].draw(scene, &frame, out);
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

void draw_figure_box(Grid *fine, const ViewFrame *frame, FigureBox box) {
    Vec3 head = { box.feet.x, box.feet.y, box.feet.z + box.height_m };
    ScreenPos feet = view_project(frame, box.feet), top_of_head = view_project(frame, head);
    int32_t w = (int32_t)ceilf(box.radius_m * 2 * frame->cpm * FINE_SCALE);
    int32_t h = (int32_t)ceilf((feet.row - top_of_head.row) * FINE_SCALE);
    if (w < FIGURE_MIN_CELLS) {
        w = FIGURE_MIN_CELLS;
    }
    if (h < FIGURE_MIN_CELLS) {
        h = FIGURE_MIN_CELLS;
    }
    int32_t left = floor_to_int(feet.col * FINE_SCALE) - w / 2;
    int32_t bottom = floor_to_int(feet.row * FINE_SCALE);
    int32_t right = left + w - 1, top = bottom - h + 1;
    Cell edge = cell_of('#', rgb_scaled(FIGURE_EDGE, box.brightness));
    Cell fill = cell_of('@', rgb_scaled(FIGURE_FILL, box.brightness));
    for (int32_t row = top; row <= bottom; row++) {
        for (int32_t col = left; col <= right; col++) {
            bool on_edge = col == left || col == right || row == top || row == bottom;
            grid_put(fine, (CellPos){ col, row }, on_edge ? edge : fill);
        }
    }
}

static Rgb rgb_scaled(Rgb c, float k) {
    return (Rgb){ (uint8_t)((float)c.r * k), (uint8_t)((float)c.g * k), (uint8_t)((float)c.b * k) };
}
