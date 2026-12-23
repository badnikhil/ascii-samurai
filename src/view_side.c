#include "view_side.h"

#include <math.h>

#define SLOPE_GLYPH_THRESHOLD 0.3f /* metres of rise per metre before the surface shows / or \ */

static const Rgb UNDERGROUND_DARK = { 30, 32, 30 };
static const Rgb UNDERGROUND_LIGHT = { 44, 48, 44 };
static const Rgb SURFACE = { 120, 140, 120 };

static void draw_ground(const Terrain *t, const ViewFrame *f, Grid *g);
static void draw_column(const ViewFrame *f, Grid *g, CellPos surface, char glyph);
static void draw_entities_far_to_near(const World *w, const ViewFrame *f, Grid *fine);
static void sort_by_depth(const Entity *ents, int32_t n, float alpha, int32_t *out_order);
static char surface_glyph(float slope);

void view_side_frame(ViewFrame *f, Vec3 look_at) {
    GridSnap row = grid_snap(-look_at.z * f->rpm);
    f->origin_row = row.cell - (int32_t)((float)f->rows * HORIZON_FRACTION);
    f->scroll.y = row.scroll;
    f->origin.y = 0;
    f->origin.z = -(float)f->origin_row / f->rpm;
    f->row_per_y_m = 0;
    f->row_per_z_m = f->rpm;
    f->depth_per_z_m = 0;
    f->slab_near_y_m = f->focus.y - SLAB_NEAR_M;
    f->slab_far_y_m = f->focus.y + SLAB_FAR_M;
}

/* the layer list: one line per system that draws in this view */
void view_side_draw(const ViewScene *scene, const ViewFrame *frame, ViewOut *out) {
    draw_ground(&scene->world->terrain, frame, &out->world);
    draw_entities_far_to_near(scene->world, frame, &out->fine);
}

/* the terrain cross-section, cut at the focus */
static void draw_ground(const Terrain *t, const ViewFrame *f, Grid *g) {
    float y = f->focus.y;
    for (int32_t col = 0; col < g->cols; col++) {
        float x = view_column_x(f, col);
        float slope = terrain_height(t, x + 0.5f, y) - terrain_height(t, x - 0.5f, y);
        ScreenPos surface = view_project(f, (Vec3){ x, y, terrain_height(t, x, y) });
        draw_column(f, g, (CellPos){ col, floor_to_int(surface.row) }, surface_glyph(slope));
    }
}

/* the surface cell, then the cross-section below it down to the bottom of the screen */
static void draw_column(const ViewFrame *f, Grid *g, CellPos surface, char glyph) {
    float x = view_column_x(f, surface.col);
    grid_put(g, surface, cell_of(glyph, SURFACE));
    for (int32_t row = surface.row + 1; row < g->rows; row++) {
        float below_surface_m = (float)(row - surface.row) / f->rpm;
        bool light = terrain_checker_light(x, below_surface_m);
        Cell cell = light ? cell_of(':', UNDERGROUND_LIGHT) : cell_of('.', UNDERGROUND_DARK);
        grid_put(g, (CellPos){ surface.col, row }, cell);
    }
}

static void draw_entities_far_to_near(const World *w, const ViewFrame *f, Grid *fine) {
    int32_t order[MAX_ENTITIES];
    sort_by_depth(w->ents, w->nents, f->alpha, order);
    for (int32_t k = 0; k < w->nents; k++) {
        const Entity *e = &w->ents[order[k]];
        Vec3 at = entity_at(e, f->alpha);
        float fade = 1 / (1 + fabsf(at.y - f->focus.y) / SLAB_FADE_M);
        draw_figure_box(fine, f, (FigureBox){ at, e->radius_m, e->height_m, fade });
    }
}

/* insertion sort, deepest (largest y) first; MAX_ENTITIES is tens, not
 * thousands */
static void sort_by_depth(const Entity *ents, int32_t n, float alpha, int32_t *out_order) {
    float depth[MAX_ENTITIES];
    for (int32_t i = 0; i < n; i++) {
        out_order[i] = i;
        depth[i] = entity_at(&ents[i], alpha).y;
    }
    for (int32_t i = 1; i < n; i++) {
        for (int32_t j = i; j > 0 && depth[out_order[j]] > depth[out_order[j - 1]]; j--) {
            int32_t swap = out_order[j];
            out_order[j] = out_order[j - 1];
            out_order[j - 1] = swap;
        }
    }
}

static char surface_glyph(float slope) {
    if (slope > SLOPE_GLYPH_THRESHOLD) {
        return '/';
    }
    if (slope < -SLOPE_GLYPH_THRESHOLD) {
        return '\\';
    }
    return '_';
}
