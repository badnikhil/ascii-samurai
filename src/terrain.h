/* terrain: the ground as a heightfield in world space, posts 1 m apart, x east
 * and y north. The posts are allocated once by terrain_init and owned by the
 * Terrain; the sim root holds the one Terrain and every other module borrows it
 * as const. terrain_height is the one sampler and takes the size from the
 * struct, so the size is a run-time choice. */
#ifndef TERRAIN_H
#define TERRAIN_H
#include <math.h>
#include <stdbool.h>
#include <stdint.h>

#include "grid.h"
#include "vec.h"

#define TERRAIN_MIN_POSTS \
    2 /* per axis: the sampler reads a post and its east and north neighbours */
/* The sampler clamps to this far inside the post count: one post spacing plus a millimetre, so the
 * cell it interpolates in always has an east and a north edge. */
#define TERRAIN_EDGE_INSET_M 1.001f

typedef struct {
    int32_t posts_x, posts_y; /* posts east and north; the ground spans [0, posts - 1] m */
    float last_x_m, last_y_m; /* the largest coordinates sampled: posts - TERRAIN_EDGE_INSET_M */
    float *height;            /* metres, posts_x * posts_y, row-major: height[x + y * posts_x] */
} Terrain;

/* Flat ground at z = 0. Allocates the posts; false (with a message) when a size is below
 * TERRAIN_MIN_POSTS or the memory is not there, and then nothing is held. */
MUST_CHECK bool terrain_init(Terrain *t, int32_t posts_x, int32_t posts_y);
void terrain_shutdown(Terrain *t); /* safe on a zeroed or already shut down Terrain */
/* adds a Gaussian hill: height_m at the centre, exp(-1/2) of it at radius_m */
void terrain_add_hill(Terrain *t, Vec2 centre_m, float height_m, float radius_m);
uint32_t terrain_hash(const Terrain *t); /* the size and every post */

/* Inline because both views sample it once per cell. Bilinear; outside the ground it returns the
 * edge height. */
static inline float terrain_height(const Terrain *t, float x, float y) {
    x = clampf(x, 0, t->last_x_m);
    y = clampf(y, 0, t->last_y_m);
    int32_t ix = (int32_t)x, iy = (int32_t)y;
    float fx = x - (float)ix, fy = y - (float)iy;
    const float *h = t->height + ix + iy * t->posts_x;
    const float *h_next_row = h + t->posts_x;
    float north = h[0] + (h[1] - h[0]) * fx;
    float south = h_next_row[0] + (h_next_row[1] - h_next_row[0]) * fx;
    return north + (south - north) * fy;
}

static inline bool terrain_checker_light(float x, float y) { /* 1 m squares, alternating */
    return (((int32_t)floorf(x) + (int32_t)floorf(y)) & 1) != 0;
}
#endif
