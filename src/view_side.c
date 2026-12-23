#include "view_side.h"

#include <math.h>

#include "sim.h"

/* A system that draws itself here includes its header under its slot, the same slots as in the
 * layer list below. */
/*  0 terrain */
/*  1 clock and calendar */
/*  2 sky */
#include "far_land.h"
#include "sky_draw.h"
/*  3 atmosphere, clouds */
/*  4 wind field */
#include "wind_draw.h"
/*  5 agents decide */
/*  6 bodies */
#include "colliders_draw.h"
/*  7 hero body */
/*  8 vegetation */
#include "grass_draw.h"
/*  9 precipitation */
/* 10 water */
/* 11 ground */
/* 12 fire */
/* 13 objects */
/* 14 particles */
/* 15 light sources */

#define SLOPE_GLYPH_THRESHOLD 0.3f /* metres of rise per metre before the surface shows / or \ */

static const Rgb UNDERGROUND_DARK = { 30, 32, 30 };
static const Rgb UNDERGROUND_LIGHT = { 44, 48, 44 };
static const Rgb BEHIND_DARK = { 40, 60, 40 };
static const Rgb BEHIND_LIGHT = { 58, 84, 54 };
static const Rgb SURFACE = { 120, 140, 120 };
static const Rgb SEA_SURFACE = { 120, 190, 220 };
static const Rgb SEA_WATER = { 34, 84, 124 };

static void draw_ground(const Terrain *t, const ViewFrame *f, ViewOut *out);
static int32_t draw_sea_column(const ViewFrame *f, Grid *g, int32_t col, float sea_level_m,
                               int32_t bed_row);
static void draw_land_behind(const Terrain *t, const ViewFrame *f, ViewOut *out);
static void draw_column(const ViewFrame *f, Grid *g, CellPos surface, char glyph);
static FlaggedCell solid(char glyph, Rgb colour);
static void draw_entities(const Sim *sim, const ViewFrame *f, ViewOut *out);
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

/* The layer list: one line per system that draws in this view, under the comment of its slot in
 * the simulation's step order, so that two systems added side by side merge without touching
 * each other. The comments stay, also when a slot is filled. The order does not decide who hides
 * whom: depth does. */
void view_side_draw(const ViewScene *scene, const ViewFrame *frame, ViewOut *out) {
    /*  0 terrain */
    draw_ground(&scene->sim->terrain, frame, out);
    /*  1 clock and calendar */
    /*  2 sky */
    sky_draw_side(&scene->sim->sky, frame, out);
    out->air.sea = scene->sim->terrain.sea_level_m > TERRAIN_NO_SEA;
    far_land_draw_side(&scene->sim->terrain, frame, &out->air);
    stars_draw_side(&scene->sim->stars, star_time_at(&scene->sim->clock, &scene->sim->sky), frame,
                    out);
    /*  3 atmosphere, clouds */
    /*  4 wind field */
    if (scene->debug_layers & DEBUG_LAYER_WIND) {
        wind_draw_side(&scene->sim->wind, &scene->sim->terrain, frame, out);
    }
    /*  5 agents decide */
    /*  6 bodies */
    draw_entities(scene->sim, frame, out);
    stones_draw_side(&scene->sim->stones, &scene->sim->bodies, frame, out);
    colliders_draw_side(&scene->sim->colliders, &scene->sim->terrain, frame, out);
    /*  7 hero body */
    view_draw_hero(scene, frame, out);
    /*  8 vegetation */
    grass_draw_side(&scene->sim->grass, &scene->sim->terrain, frame, out);
    /*  9 precipitation */
    /* 10 water */
    /* 11 ground */
    /* 12 fire */
    /* 13 objects */
    /* 14 particles */
    /* 15 light sources */
}

/* the terrain cross-section, cut at the focus: everything in it is at the focus's depth */
static void draw_ground(const Terrain *t, const ViewFrame *f, ViewOut *out) {
    Grid *g = &out->world;
    float y = f->focus.y;
    for (int32_t col = 0; col < g->cols; col++) {
        float x = view_column_x(f, col);
        float slope = terrain_height(t, x + 0.5f, y) - terrain_height(t, x - 0.5f, y);
        float surface_m = terrain_height(t, x, y);
        int32_t surface_row = floor_to_i32(view_project(f, (Vec3){ x, y, surface_m }).row);
        draw_column(f, g, (CellPos){ col, surface_row }, surface_glyph(slope));
        if (surface_m < t->sea_level_m) {
            surface_m = t->sea_level_m;
            surface_row = draw_sea_column(f, g, col, surface_m, surface_row);
        }
        out->top_rows[col] = surface_row < g->rows ? surface_row : g->rows;
        out->height_rows[col] = surface_m;
    }
    draw_land_behind(t, f, out);
}

/* The water over the sea bed; returns the row of its surface. All of it is solid, the row of the
 * waves too, or stars would shine under them. The row of the bed is written once more: its line
 * stays, but now has water behind it instead of the sky. */
static int32_t draw_sea_column(const ViewFrame *f, Grid *g, int32_t col, float sea_level_m,
                               int32_t bed_row) {
    ScreenPos surface = view_project(f, (Vec3){ 0, f->focus.y, sea_level_m });
    int32_t top = floor_to_i32(surface.row);
    int32_t bottom = bed_row < g->rows ? bed_row : g->rows - 1;
    for (int32_t row = top; row <= bottom; row++) {
        FlaggedCell cell = row > top ? solid('-', SEA_WATER) : solid('~', SEA_SURFACE);
        grid_put_flagged(g, (CellPos){ col, row }, surface.depth_m, cell);
    }
    return top;
}

/* The land that rises above the cut further back, near to far, so a hill hides who stands behind
 * it. Between two rows of posts the height is linear in y, so its highest points are at the
 * posts: one sample per metre misses no ridge. Each column remembers the highest land it has
 * met and the highest row it has filled; a cell takes the depth of the first land to reach it.
 * The filled row itself is written once more: it stays as it is, but now has land behind it.
 * PERF: about 30 rows of posts a frame and most samples are not higher, so that is one float
 * compare before any projection. */
static void draw_land_behind(const Terrain *t, const ViewFrame *f, ViewOut *out) {
    float *highest_m = out->height_rows;
    for (float y = ceilf(f->focus.y); y <= f->slab_far_y_m; y++) {
        float brightness = view_slab_look(f, (Vec3){ 0, y, 0 }, 0).brightness;
        FlaggedCell dark = solid('.', rgb_scaled(BEHIND_DARK, brightness));
        FlaggedCell light = solid(':', rgb_scaled(BEHIND_LIGHT, brightness));
        for (int32_t col = 0; col < f->cols; col++) {
            float x = view_column_x(f, col), land_m = terrain_height(t, x, y);
            if (land_m <= highest_m[col]) {
                continue;
            }
            highest_m[col] = land_m;
            int32_t landed = floor_to_i32(view_project(f, (Vec3){ x, y, land_m }).row);
            FlaggedCell cell = terrain_checker_light(x, y) ? light : dark;
            for (int32_t row = landed < 0 ? 0 : landed; row <= out->top_rows[col]; row++) {
                grid_put_flagged(&out->world, (CellPos){ col, row }, y, cell);
            }
            out->top_rows[col] = landed < out->top_rows[col] ? landed : out->top_rows[col];
        }
    }
}

/* the surface cell, which has the sky above its line, then the cross-section below it down to the
 * bottom of the screen */
static void draw_column(const ViewFrame *f, Grid *g, CellPos surface, char glyph) {
    float x = view_column_x(f, surface.col), depth_m = f->focus.y;
    grid_put_depth(g, surface, depth_m, cell_of(glyph, SURFACE));
    for (int32_t row = surface.row + 1; row < g->rows; row++) {
        float below_surface_m = (float)(row - surface.row) / f->rpm;
        bool light = terrain_checker_light(x, below_surface_m);
        FlaggedCell cell = light ? solid(':', UNDERGROUND_LIGHT) : solid('.', UNDERGROUND_DARK);
        grid_put_flagged(g, (CellPos){ surface.col, row }, depth_m, cell);
    }
}

static FlaggedCell solid(char glyph, Rgb colour) {
    return (FlaggedCell){ cell_of(glyph, colour), CELL_SOLID };
}

static void draw_entities(const Sim *sim, const ViewFrame *f, ViewOut *out) {
    const World *w = &sim->world;
    for (int32_t i = 0; i < w->nents; i++) {
        const Entity *e = &w->ents[i];
        if (i == sim->hero_entity) {
            continue; /* she has a body of her own */
        }
        FigureBox box = { entity_at(e, f->alpha), e->radius_m, e->height_m, 1, 0, FIGURE_PERSON };
        draw_figure_box_in_slab(&out->fine, f, box);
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
