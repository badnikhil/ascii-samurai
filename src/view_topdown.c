#include "view_topdown.h"

#include <float.h>
#include <math.h>

#define SLOPE_SHADE_PER_M 0.7f /* brightness per metre of north-south slope: lit from the south */
#define GROUND_ROWS_BELOW 8    /* world rows below the screen that a hill can still lift into it */

static const Rgb GROUND_DARK = { 34, 38, 34 };
static const Rgb GROUND_LIGHT = { 58, 66, 58 };

static void draw_ground(const Terrain *t, const ViewFrame *f, ViewOut *out);
static void fill_height_row(const Terrain *t, const ViewFrame *f, int32_t row, float *out_heights);
static void draw_ground_row(const ViewFrame *f, Grid *g, int32_t row, const float *const *heights);
static void draw_entities(const World *w, const ViewFrame *f, Grid *fine);
static Rgb shaded(Rgb c, float shade);

void view_topdown_frame(ViewFrame *f, Vec3 look_at) {
    GridSnap row = grid_snap(-look_at.y * f->rpm);
    f->origin_row = row.cell - f->rows / 2;
    f->scroll.y = row.scroll;
    f->origin.y = -(float)f->origin_row / f->rpm;
    f->origin.z = 0;
    f->row_per_y_m = f->rpm;
    f->row_per_z_m = f->rpm * OBLIQUE_Z;
    f->depth_per_z_m = -1 / OBLIQUE_Z;
    f->slab_near_y_m = -FLT_MAX;
    f->slab_far_y_m = FLT_MAX;
}

/* the layer list: one line per system that draws in this view */
void view_topdown_draw(const ViewScene *scene, const ViewFrame *frame, ViewOut *out) {
    draw_ground(&scene->world->terrain, frame, out);
    draw_entities(scene->world, frame, &out->fine);
}

/* far (north) to near, so a hill overwrites what lies behind it; three height
 * rows ride along for the slope */
static void draw_ground(const Terrain *t, const ViewFrame *f, ViewOut *out) {
    Grid *g = &out->world;
    int32_t cols = g->cols, first = -1, last = g->rows + GROUND_ROWS_BELOW;
    float *rows[HEIGHT_ROWS] = { out->height_rows, out->height_rows + cols,
                                 out->height_rows + 2 * cols };
    fill_height_row(t, f, first - 1, rows[0]);
    fill_height_row(t, f, first, rows[1]);
    for (int32_t row = first; row < last; row++) {
        fill_height_row(t, f, row + 1, rows[2]);
        draw_ground_row(f, g, row, (const float *const *)rows);
        float *north = rows[0];
        rows[0] = rows[1];
        rows[1] = rows[2];
        rows[2] = north;
    }
}

static void fill_height_row(const Terrain *t, const ViewFrame *f, int32_t row, float *out_heights) {
    float y = f->origin.y - ((float)row + 0.5f) / f->rpm;
    for (int32_t col = 0; col < f->cols; col++) {
        float x = view_column_x(f, col);
        out_heights[col] = terrain_height(t, x, y);
    }
}

static void draw_ground_row(const ViewFrame *f, Grid *g, int32_t row, const float *const *heights) {
    const float *north = heights[0], *here = heights[1], *south = heights[2];
    float y = f->origin.y - ((float)row + 0.5f) / f->rpm;
    for (int32_t col = 0; col < g->cols; col++) {
        float x = view_column_x(f, col);
        float slope = north[col] - south[col];
        float shade = 1 + slope * SLOPE_SHADE_PER_M;
        int32_t screen_row = (int32_t)floorf((float)row - here[col] * f->row_per_z_m);
        bool light = terrain_checker_light(x, y);
        Cell cell = light ? cell_of(':', shaded(GROUND_LIGHT, shade))
                          : cell_of('.', shaded(GROUND_DARK, shade));
        grid_put(g, (CellPos){ col, screen_row }, cell);
    }
}

static void draw_entities(const World *w, const ViewFrame *f, Grid *fine) {
    for (int32_t i = 0; i < w->nents; i++) {
        const Entity *e = &w->ents[i];
        draw_figure_box(fine, f,
                        (FigureBox){ entity_at(e, f->alpha), e->radius_m, e->height_m, 1 });
    }
}

static Rgb shaded(Rgb c, float shade) {
    return (Rgb){ (uint8_t)clampf((float)c.r * shade, 0, 255),
                  (uint8_t)clampf((float)c.g * shade, 0, 255),
                  (uint8_t)clampf((float)c.b * shade, 0, 255) };
}
