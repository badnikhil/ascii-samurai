/* terrain_erosion: what water and gravity do to a grid of heights. Drainage finds, for every post,
 * the neighbour its water runs to and how much land drains through it (priority flood, Barnes et
 * al. 2014); river erosion cuts each post towards that neighbour, faster the more water passes
 * (the stream-power law, solved implicitly as in Braun and Willett 2013); the slope limit is where
 * loose ground slides. Heights below 0 are sea: water arrives there, nothing is cut or filled.
 * Runs at start-up only. No libm but sqrtf, which IEEE 754 rounds exactly, so the same input gives
 * the same bits on every machine. */
#ifndef TERRAIN_EROSION_H
#define TERRAIN_EROSION_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "must_check.h"

typedef struct { /* borrowed heights, row-major, south row first */
    float *height_m;
    int32_t cols, rows;
    float spacing_m;
} HeightGrid;

typedef struct {
    float height_m;
    int32_t post;
} FloodPost;

typedef struct {
    int32_t *order;      /* every post once, each one after the post it drains to */
    int32_t *downstream; /* the neighbour a post drains to; itself on the border */
    float *catchment_m2; /* the land and sea that drains through a post, its own square included */
    FloodPost *heap;     /* scratch of the flood */
    int32_t heap_count;
    uint32_t seed; /* of the ways water takes over filled ground; 0 unless the caller sets it */
} Drainage;

typedef struct {
    const float *uplift_m; /* per post, raised in each round; NULL = none */
    float incision;        /* (rate x time) of a round: how far a river cuts towards its bed */
    float hillslope_m2;    /* the catchment below which a slope is a hillside, not a stream */
    int32_t rounds;
} RiverErosion;

/* room for grids of up to `posts` posts; false (with a message) when the memory is not there */
MUST_CHECK bool drainage_init(Drainage *d, int32_t posts);
void drainage_free(Drainage *d); /* safe on a zeroed Drainage */

/* Fills the pits: afterwards every post at 0 or above has a lower neighbour, `downstream`, and the
 * way down ends in the sea or at the border. Sea without a way to the border over sea becomes
 * land. Sets order, downstream and catchment_m2. */
void drainage_route(Drainage *d, HeightGrid grid);

/* `rounds` times: route the water, then raise the land by the uplift and cut the rivers */
void terrain_erode_rivers(Drainage *d, HeightGrid grid, const RiverErosion *erosion);

/* Lowers posts until no slope between neighbours, diagonals included, is above max_slope (rise
 * over run). Leaves no pit where there was none. */
void terrain_limit_slope(HeightGrid grid, float max_slope);
#endif
