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
#define TERRAIN_SEA_LEVEL_M 0.0f
#define TERRAIN_NO_SEA                                                        \
    (-INFINITY) /* the sea level of ground without a sea: nothing is below it \
                 */
/* Catchments are stored as the root of their area in steps of 1/63 m: 1 m^2 to 1 km^2 in 16 bits,
 * within 2 % at the small end and 0.01 % at the large one. */
#define CATCHMENT_STEPS_PER_M 63.0f

#define TERRAIN_COARSE_M 8 /* from one coarse post to the next */

typedef struct {
    int32_t posts_x, posts_y; /* posts east and north; the ground spans [0, posts - 1] m */
    float last_x_m, last_y_m; /* the largest coordinates sampled: posts - TERRAIN_EDGE_INSET_M */
    float min_height_m, max_height_m; /* the lowest and the highest post */
    float sea_level_m;                /* ground below it is under water, or TERRAIN_NO_SEA */
    uint32_t posts_hash;              /* of all posts, as terrain_update_height_bounds found them */
    float *height;       /* metres, posts_x * posts_y, row-major: height[x + y * posts_x] */
    uint16_t *catchment; /* per post, see terrain_catchment_m2; NULL when nobody routed the water */
    /* The land in large, for looking far: one mean height for each 8 m square, coarse_x * coarse_y,
     * the first on the ground's south-west corner. */
    int32_t coarse_x, coarse_y;
    float *coarse;
} Terrain;

/* Flat ground at z = 0. Allocates the posts; false (with a message) when a size is below
 * TERRAIN_MIN_POSTS or the memory is not there, and then nothing is held. */
MUST_CHECK bool terrain_init(Terrain *t, int32_t posts_x, int32_t posts_y);
void terrain_shutdown(Terrain *t); /* safe on a zeroed or already shut down Terrain */
/* adds a Gaussian hill: height_m at the centre, exp(-1/2) of it at radius_m */
void terrain_add_hill(Terrain *t, Vec2 centre_m, float height_m, float radius_m);
/* room for the catchments, all 0; false (with a message) when the memory is not there */
MUST_CHECK bool terrain_add_catchments(Terrain *t);
/* Sets min_height_m, max_height_m, coarse and posts_hash from the posts. Whoever writes heights
 * calls it afterwards: the views rely on the bounds, and ground above the maximum leaves holes in
 * the picture; terrain_hash does not see the new heights before. */
void terrain_update_height_bounds(Terrain *t);
/* the size, the sea level and every post; reads posts_hash, not the posts, so it costs nothing */
uint32_t terrain_hash(const Terrain *t);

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

/* The same in large and smooth, within a few metres of terrain_height. */
static inline float terrain_coarse_height(const Terrain *t, float x, float y) {
    x = terrain_clamp(x, t->last_x_m) / TERRAIN_COARSE_M;
    y = terrain_clamp(y, t->last_y_m) / TERRAIN_COARSE_M;
    const int32_t ix = (int32_t)x, iy = (int32_t)y;
    const float *south = t->coarse + ix + (ptrdiff_t)iy * t->coarse_x, *north = south + t->coarse_x;
    const float fx = x - (float)ix;
    const float low = lerpf(south[0], south[1], fx), high = lerpf(north[0], north[1], fx);
    return lerpf(low, high, y - (float)iy);
}

typedef struct {
    double height_m; /* double: the difference of two nearby heights must keep its low bits */
    float slope_x, slope_y; /* dz/dx and dz/dy of the bilinear patch, metres per metre */
} TerrainSample;

/* Height and gradient at once, for contact. Past the border the ground runs on level in the
 * direction that left it. */
static inline TerrainSample terrain_sample(const Terrain *t, float x, float y) {
    float cx = terrain_clamp(x, t->last_x_m), cy = terrain_clamp(y, t->last_y_m);
    int32_t ix = (int32_t)cx, iy = (int32_t)cy;
    float fx = cx - (float)ix, fy = cy - (float)iy;
    const float *south = t->height + ix + (ptrdiff_t)iy * t->posts_x;
    const float *north = south + t->posts_x;
    float rise_south = south[1] - south[0], rise_north = north[1] - north[0];
    double at_south = (double)south[0] + (double)rise_south * (double)fx;
    double at_north = (double)north[0] + (double)rise_north * (double)fx;
    TerrainSample s;
    s.height_m = at_south + (at_north - at_south) * (double)fy;
    s.slope_x = cx == x ? rise_south + (rise_north - rise_south) * fy : 0;
    s.slope_y = cy == y ? (float)(at_north - at_south) : 0;
    return s;
}

/* An upper bound of the ground's height within `reach_m` of (x, y) along each axis: the highest
 * post of the cells that square touches. */
static inline float terrain_highest_within(const Terrain *t, float x, float y, float reach_m) {
    int32_t x0 = (int32_t)terrain_clamp(x - reach_m, t->last_x_m);
    int32_t x1 = (int32_t)terrain_clamp(x + reach_m, t->last_x_m) + 1;
    int32_t y0 = (int32_t)terrain_clamp(y - reach_m, t->last_y_m);
    int32_t y1 = (int32_t)terrain_clamp(y + reach_m, t->last_y_m) + 1;
    float highest = t->height[x0 + (ptrdiff_t)y0 * t->posts_x];
    for (int32_t iy = y0; iy <= y1; iy++) {
        const float *row = t->height + (ptrdiff_t)iy * t->posts_x;
        for (int32_t ix = x0; ix <= x1; ix++) {
            highest = row[ix] > highest ? row[ix] : highest;
        }
    }
    return highest;
}

/* unit vector, straight out of the ground */
static inline Vec3 terrain_normal(const Terrain *t, float x, float y) {
    TerrainSample ground = terrain_sample(t, x, y);
    return vec3_norm((Vec3){ -ground.slope_x, -ground.slope_y, 1 });
}

/* rise over run for someone going in `direction` (a unit vector): above 0 is uphill */
static inline float terrain_slope(const Terrain *t, float x, float y, Vec2 direction) {
    TerrainSample ground = terrain_sample(t, x, y);
    return ground.slope_x * direction.x + ground.slope_y * direction.y;
}

/* the area whose water runs through the nearest post: large along a valley floor, small on a
 * ridge. 0 on ground whose water was never routed. */
static inline float terrain_catchment_m2(const Terrain *t, float x, float y) {
    if (!t->catchment) {
        return 0;
    }
    int32_t ix = (int32_t)(terrain_clamp(x, t->last_x_m) + 0.5f);
    int32_t iy = (int32_t)(terrain_clamp(y, t->last_y_m) + 0.5f);
    float root_m = (float)t->catchment[ix + (ptrdiff_t)iy * t->posts_x] / CATCHMENT_STEPS_PER_M;
    return root_m * root_m;
}

static inline bool terrain_checker_light(float x, float y) { /* 1 m squares, alternating */
    return ((floor_to_i32(x) + floor_to_i32(y)) & 1) != 0;
}
#endif
