/* view_grounds: the small grounds the view tests draw. Each function gives the Sim one ground and
 * no bodies, whatever it held before. The Sim is a static of its test, so it starts out zeroed;
 * its posts are allocated once and kept until the process ends. */
#ifndef VIEW_GROUNDS_H
#define VIEW_GROUNDS_H
#include <math.h>
#include <stdlib.h>

#include "rgbf.h"
#include "sim.h"

#define HILL_X_M 64.0f /* the one hill of ground_hill: 2.5 m high, 9 m to exp(-1/2) of it */
#define HILL_Y_M 64.0f
#define WALL_HEIGHT_M 3.0f
#define WALL_SOUTH_POST 60 /* the wall stands on terrain rows 60..62, right across the map */
#define WALL_NORTH_POST 62
#define CLIFF_RUN_M 4.0f

static inline void ground_level(Sim *sim, float height_m) {
    if (!sim->terrain.height && !sim_init(sim, &(SimConfig){ .seed = 1 })) {
        abort(); /* sim_init has said why */
    }
    Terrain *t = &sim->terrain;
    sim->world.nents = 0;
    for (int32_t i = 0; i < t->posts_x * t->posts_y; i++) {
        t->height[i] = height_m;
    }
    terrain_update_height_bounds(t);
}

static inline void ground_hill(Sim *sim) {
    ground_level(sim, 0);
    terrain_add_hill(&sim->terrain, (Vec2){ HILL_X_M, HILL_Y_M }, 2.5f, 9);
}

static inline void ground_wall(Sim *sim) {
    ground_level(sim, 0);
    Terrain *t = &sim->terrain;
    for (int32_t i = WALL_SOUTH_POST * t->posts_x; i < (WALL_NORTH_POST + 1) * t->posts_x; i++) {
        t->height[i] = WALL_HEIGHT_M;
    }
    terrain_update_height_bounds(t);
}

/* level ground, then a face that climbs to the north from y = from_m, slope metres per metre
 * (negative: it falls away to the north), and level ground again after CLIFF_RUN_M metres */
static inline void ground_cliff(Sim *sim, float from_m, float slope) {
    ground_level(sim, 0);
    Terrain *t = &sim->terrain;
    float base_m = slope < 0 ? -slope * CLIFF_RUN_M : 0;
    for (int32_t i = 0; i < t->posts_x * t->posts_y; i++) {
        float along_m = clampf((float)(i / t->posts_x) - from_m, 0, CLIFF_RUN_M);
        t->height[i] = base_m + along_m * slope;
    }
    terrain_update_height_bounds(t);
}

/* a plane that climbs to the east (or falls, for a negative slope) and is height_m high at x_m */
static inline void ground_plane(Sim *sim, float slope, float x_m, float height_m) {
    ground_level(sim, 0);
    Terrain *t = &sim->terrain;
    for (int32_t i = 0; i < t->posts_x * t->posts_y; i++) {
        t->height[i] = height_m + slope * ((float)(i % t->posts_x) - x_m);
    }
    terrain_update_height_bounds(t);
}

/* what the side view draws of the ground on the figure grid: its lines, and earth under them */
static inline bool is_ground_on_figure_grid(uint8_t glyph) {
    return glyph == '_' - GLYPH_FIRST || glyph == GLYPH_PAPER ||
           (glyph >= GLYPH_STROKE_BAR && glyph <= GLYPH_STROKE_BACKSLASH);
}

/* the colour round the ink of a cell, linear, as the renderer finds it */
static inline Rgbf paper_of(const Grid *g, int32_t index) {
    const float part = (float)(g->flags[index] >> CELL_PAPER_SHIFT) / CELL_PAPER_STEPS;
    const Cell c = g->cells[index];
    const Rgbf ink = { powf((float)c.r / 255, 2.2f), powf((float)c.g / 255, 2.2f),
                       powf((float)c.b / 255, 2.2f) };
    return rgbf_scaled(ink, part * part);
}

/* over cells first, first + 1 .. of each of some rows */
static inline Rgbf mean_paper(const Grid *g, CellPos first, CellPos size) {
    Rgbf sum = { 0, 0, 0 };
    for (int32_t i = 0; i < size.col * size.row; i++) {
        const CellPos at = { first.col + i % size.col, first.row + i / size.col };
        sum = rgbf_add(sum, paper_of(g, at.col + at.row * g->cols));
    }
    return rgbf_scaled(sum, 1 / (float)(size.col * size.row));
}

/* for a frame or a picture in which the ground does not matter */
static inline const Sim *level_ground(void) {
    static Sim level;
    if (!level.terrain.height) {
        ground_level(&level, 0);
    }
    return &level;
}
#endif
