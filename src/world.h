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
    float min_height_m, max_height_m; /* bounds of height[]: whoever writes heights keeps them */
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

static inline bool terrain_checker_light(float x, float y) { /* 1 m squares, alternating */
    return ((floor_to_int(x) + floor_to_int(y)) & 1) != 0;
}
#endif
