/* terrain: the ground as a heightfield in world space, posts 1 m apart, x east
 * and y north. The posts are allocated once by terrain_init and owned by the
 * Terrain; the sim root holds the one Terrain and every other module borrows it
 * as const. terrain_height is the one sampler and takes the size from the
 * struct, so the size is a run-time choice. */
#ifndef TERRAIN_H
#define TERRAIN_H
#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "must_check.h"
#include "vec.h"

/* per axis: the sampler reads a post and its east and north neighbours */
#define TERRAIN_MIN_POSTS 2
/* The sampler clamps to this far inside the post count: one post spacing plus a millimetre, so the
 * cell it interpolates in always has an east and a north edge. */
#define TERRAIN_EDGE_INSET_M 1.001f

typedef struct {
    int32_t posts_x, posts_y; /* posts east and north; the ground spans [0, posts - 1] m */
    float last_x_m, last_y_m; /* the largest coordinates sampled: posts - TERRAIN_EDGE_INSET_M */
    float min_height_m, max_height_m; /* the lowest and the highest post */
    float *height; /* metres, posts_x * posts_y, row-major: height[x + y * posts_x] */
} Terrain;

/* Flat ground at z = 0. Allocates the posts; false (with a message) when a size is below
 * TERRAIN_MIN_POSTS or the memory is not there, and then nothing is held. */
MUST_CHECK bool terrain_init(Terrain *t, int32_t posts_x, int32_t posts_y);
void terrain_shutdown(Terrain *t); /* safe on a zeroed or already shut down Terrain */
/* adds a Gaussian hill: height_m at the centre, exp(-1/2) of it at radius_m */
void terrain_add_hill(Terrain *t, Vec2 centre_m, float height_m, float radius_m);
/* Sets min_height_m and max_height_m from the posts. Whoever writes heights calls it afterwards:
 * the views rely on both, and ground above the maximum leaves holes in the picture. */
void terrain_update_height_bounds(Terrain *t);
uint32_t terrain_hash(const Terrain *t); /* the size and every post */

/* A coordinate moved onto the ground, [0, last_m]. NaN gives 0, so no value can make the sampler
 * read outside the posts. */
static inline float terrain_clamp(float coordinate_m, float last_m) {
    return coordinate_m > 0 ? (coordinate_m < last_m ? coordinate_m : last_m) : 0;
}

/* Inline because both views sample it once per cell. Bilinear; outside the ground it returns the
 * edge height. */
static inline float terrain_height(const Terrain *t, float x, float y) {
    x = terrain_clamp(x, t->last_x_m);
    y = terrain_clamp(y, t->last_y_m);
    int32_t ix = (int32_t)x, iy = (int32_t)y;
    float fx = x - (float)ix, fy = y - (float)iy;
    const float *h = t->height + ix + (ptrdiff_t)iy * t->posts_x;
    const float *h_next_row = h + t->posts_x;
    float south = h[0] + (h[1] - h[0]) * fx;
    float north = h_next_row[0] + (h_next_row[1] - h_next_row[0]) * fx;
    return south + (north - south) * fy;
}

static inline bool terrain_checker_light(float x, float y) { /* 1 m squares, alternating */
    return ((floor_to_i32(x) + floor_to_i32(y)) & 1) != 0;
}
#endif
