/* world: the simulation state in SI units, independent of any view. Axes x
 * east, y north, z up, metres; time in seconds; gravity on z. The terrain is a
 * heightfield sampled every metre; entities are points with a radius and a
 * height. The engine core has one entity (the marker) and a checker ground with
 * one hill. */
#ifndef WORLD_H
#define WORLD_H
#include <math.h>
#include <stdbool.h>
#include <stdint.h>

#include "rng.h"
#include "vec.h"

#define GRAVITY_MPS2 9.81f
#define TERRAIN_W 128 /* metres; samples 1 m apart */
#define TERRAIN_H 128
#define TERRAIN_LAST_X (TERRAIN_W - 1.001f)
#define TERRAIN_LAST_Y (TERRAIN_H - 1.001f)
#define MAX_ENTITIES 64
#define JUMP_MPS 4.0f

typedef struct {
    Vec3 pos, prev, vel; /* prev = pos at the previous step, for render interpolation */
    float radius_m, height_m;
    bool grounded;
} Entity;

typedef struct {
    float height[TERRAIN_W * TERRAIN_H];
} Terrain;

typedef struct {
    Terrain terrain;
    Entity ents[MAX_ENTITIES];
    int32_t nents;
    Rng rng;
    uint32_t step;
} World;

void world_init(World *w, uint32_t seed);
int32_t world_add_entity(World *w, Vec3 pos, float radius_m, float height_m); /* -1 when full */
void world_step(World *w, float dt_s);
void entity_set_walk(Entity *e, Vec2 direction, float speed_mps); /* direction is normalised */
void entity_jump(Entity *e);                                      /* only when grounded */

/* inline: sampled per cell by both views (P3) */
static inline float terrain_height(const Terrain *t, float x, float y) {
    x = clampf(x, 0, TERRAIN_LAST_X);
    y = clampf(y, 0, TERRAIN_LAST_Y);
    int32_t ix = (int32_t)x, iy = (int32_t)y;
    float fx = x - (float)ix, fy = y - (float)iy;
    const float *h = t->height + ix + iy * TERRAIN_W;
    float north = h[0] + (h[1] - h[0]) * fx;
    float south = h[TERRAIN_W] + (h[TERRAIN_W + 1] - h[TERRAIN_W]) * fx;
    return north + (south - north) * fy;
}

typedef struct {
    double height_m; /* double: the difference of two nearby heights must keep its low bits */
    float slope_x, slope_y; /* dz/dx and dz/dy of the bilinear patch, metres per metre */
} TerrainSample;

/* height and gradient at once, for contact. Past the border the terrain
 * continues level in the direction that left it. x, y finite. */
static inline TerrainSample terrain_sample(const Terrain *t, float x, float y) {
    float cx = clampf(x, 0, TERRAIN_LAST_X), cy = clampf(y, 0, TERRAIN_LAST_Y);
    int32_t ix = (int32_t)cx, iy = (int32_t)cy;
    float fx = cx - (float)ix, fy = cy - (float)iy;
    const float *h = t->height + ix + iy * TERRAIN_W;
    float rise_y0 = h[1] - h[0], rise_y1 = h[TERRAIN_W + 1] - h[TERRAIN_W];
    double at_y0 = (double)h[0] + (double)rise_y0 * (double)fx;
    double at_y1 = (double)h[TERRAIN_W] + (double)rise_y1 * (double)fx;
    TerrainSample s;
    s.height_m = at_y0 + (at_y1 - at_y0) * (double)fy;
    s.slope_x = cx == x ? rise_y0 + (rise_y1 - rise_y0) * fy : 0;
    s.slope_y = cy == y ? (float)(at_y1 - at_y0) : 0;
    return s;
}

/* an upper bound of the terrain's height within `reach_m` of (x, y) along each
 * axis: the highest post of the cells that square touches. x, y finite. */
static inline float terrain_highest_within(const Terrain *t, float x, float y, float reach_m) {
    int32_t x0 = (int32_t)clampf(x - reach_m, 0, TERRAIN_LAST_X);
    int32_t x1 = (int32_t)clampf(x + reach_m, 0, TERRAIN_LAST_X) + 1;
    int32_t y0 = (int32_t)clampf(y - reach_m, 0, TERRAIN_LAST_Y);
    int32_t y1 = (int32_t)clampf(y + reach_m, 0, TERRAIN_LAST_Y) + 1;
    float highest = t->height[x0 + y0 * TERRAIN_W];
    for (int32_t iy = y0; iy <= y1; iy++) {
        const float *row = t->height + iy * TERRAIN_W;
        for (int32_t ix = x0; ix <= x1; ix++) {
            highest = row[ix] > highest ? row[ix] : highest;
        }
    }
    return highest;
}

static inline bool terrain_checker_light(float x, float y) { /* 1 m squares, alternating */
    return (((int32_t)floorf(x) + (int32_t)floorf(y)) & 1) != 0;
}
#endif
