#include "view_side.h"

#include <math.h>

#define SLOPE_GLYPH_THRESHOLD 0.3f /* metres of rise per metre before the surface shows / or \ */

static const Rgb UNDERGROUND_DARK = { 30, 32, 30 };
static const Rgb UNDERGROUND_LIGHT = { 44, 48, 44 };
static const Rgb SURFACE = { 120, 140, 120 };

static void draw_ground(const Terrain *t, const ViewFrame *f, Grid *g);
static void draw_column(const ViewFrame *f, Grid *g, CellPos surface, char glyph);
static void draw_entities(const World *w, const ViewFrame *f, Grid *fine);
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
    draw_entities(scene->world, frame, &out->fine);
}

/* the terrain cross-section, cut at the focus: everything in it is at the focus's depth */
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
    float x = view_column_x(f, surface.col), depth_m = f->focus.y;
    grid_put_depth(g, surface, depth_m, cell_of(glyph, SURFACE));
    for (int32_t row = surface.row + 1; row < g->rows; row++) {
        float below_surface_m = (float)(row - surface.row) / f->rpm;
        bool light = terrain_checker_light(x, below_surface_m);
        Cell cell = light ? cell_of(':', UNDERGROUND_LIGHT) : cell_of('.', UNDERGROUND_DARK);
        grid_put_depth(g, (CellPos){ surface.col, row }, depth_m, cell);
    }
}

static void draw_entities(const World *w, const ViewFrame *f, Grid *fine) {
    for (int32_t i = 0; i < w->nents; i++) {
        const Entity *e = &w->ents[i];
        Vec3 at = entity_at(e, f->alpha);
        SlabLook look = view_slab_look(f, at.y, e->height_m);
        if (look.slab != SLAB_OUT) {
            FigureBox box = { at, e->radius_m, e->height_m, look.brightness, look.flags };
            draw_figure_box(fine, f, box);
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
