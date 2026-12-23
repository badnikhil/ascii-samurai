#include "terrain_erosion.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include "hash.h"

#define NEIGHBOURS 8
#define DIAGONAL 1.41421356f /* times the spacing */
/* A filled pit still slopes to its outlet by up to twice this much per post. Uneven, or the water
 * would cross it in straight lines. */
#define FILL_RISE_M 1e-4f
#define FILL_SALT 0x46494C4Cu
#define NOT_REACHED (-1)

/* the four straight neighbours first: of two equally low ones the nearer is taken */
static const int32_t STEP_COL[NEIGHBOURS] = { 1, -1, 0, 0, 1, 1, -1, -1 };
static const int32_t STEP_ROW[NEIGHBOURS] = { 0, 0, 1, -1, 1, -1, 1, -1 };

static void flood_from_border(Drainage *d, HeightGrid grid);
static void flood_neighbours(Drainage *d, HeightGrid grid, FloodPost from);
static float filled_height(float height_m, FloodPost from, float unevenness);
static void sum_catchments(Drainage *d, HeightGrid grid);
static void cut_rivers(const Drainage *d, HeightGrid grid, const RiverErosion *erosion);
static void heap_push(Drainage *d, FloodPost item);
static FloodPost heap_pop(Drainage *d);
static float lowered_by_row(const float *row, int32_t col, int32_t cols, const float rise_m[2]);

bool drainage_init(Drainage *d, int32_t posts) {
    size_t count = (size_t)posts;
    *d = (Drainage){ .order = malloc(count * sizeof *d->order),
                     .downstream = malloc(count * sizeof *d->downstream),
                     .catchment_m2 = malloc(count * sizeof *d->catchment_m2),
                     .heap = malloc(count * sizeof *d->heap) };
    if (!d->order || !d->downstream || !d->catchment_m2 || !d->heap) {
        fprintf(stderr, "terrain: cannot allocate the drainage of %d posts\n", posts);
        drainage_free(d);
        return false;
    }
    return true;
}

void drainage_free(Drainage *d) {
    free(d->order);
    free(d->downstream);
    free(d->catchment_m2);
    free(d->heap);
    *d = (Drainage){ 0 };
}

void drainage_route(Drainage *d, HeightGrid grid) {
    flood_from_border(d, grid);
    sum_catchments(d, grid);
}

void terrain_erode_rivers(Drainage *d, HeightGrid grid, const RiverErosion *erosion) {
    for (int32_t round = 0; round < erosion->rounds; round++) {
        drainage_route(d, grid);
        cut_rivers(d, grid, erosion);
    }
}

/* Two sweeps carry "at most this much above that neighbour" over the whole grid, as in a chamfer
 * distance transform: the way from any post to the one that limits it uses four of the eight
 * directions in the first sweep and the other four in the second. */
void terrain_limit_slope(HeightGrid grid, float max_slope) {
    const float straight_m = max_slope * grid.spacing_m;
    const float rise_m[2] = { straight_m, straight_m * DIAGONAL };
    const int32_t cols = grid.cols;
    for (int32_t row = 0; row < grid.rows; row++) {
        float *here = grid.height_m + (ptrdiff_t)row * cols;
        for (int32_t col = 0; col < cols; col++) {
            float limit = col > 0 ? here[col - 1] + straight_m : here[col];
            limit = row > 0 ? fminf(limit, lowered_by_row(here - cols, col, cols, rise_m)) : limit;
            here[col] = fminf(here[col], limit);
        }
    }
    for (int32_t row = grid.rows - 1; row >= 0; row--) {
        float *here = grid.height_m + (ptrdiff_t)row * cols;
        for (int32_t col = cols - 1; col >= 0; col--) {
            float limit = col < cols - 1 ? here[col + 1] + straight_m : here[col];
            limit = row < grid.rows - 1
                        ? fminf(limit, lowered_by_row(here + cols, col, cols, rise_m))
                        : limit;
            here[col] = fminf(here[col], limit);
        }
    }
}

/* the highest a post may stand over the three posts next to it in a neighbouring row */
static float lowered_by_row(const float *row, int32_t col, int32_t cols, const float rise_m[2]) {
    float limit = row[col] + rise_m[0];
    if (col > 0) {
        limit = fminf(limit, row[col - 1] + rise_m[1]);
    }
    if (col < cols - 1) {
        limit = fminf(limit, row[col + 1] + rise_m[1]);
    }
    return limit;
}

/* The water level rises from the border inwards: the lowest post reached so far is always handled
 * next, so each post is first reached over the lowest pass there is. */
static void flood_from_border(Drainage *d, HeightGrid grid) {
    const int32_t posts = grid.cols * grid.rows;
    d->heap_count = 0;
    for (int32_t post = 0; post < posts; post++) {
        int32_t col = post % grid.cols, row = post / grid.cols;
        bool border = col == 0 || row == 0 || col == grid.cols - 1 || row == grid.rows - 1;
        d->downstream[post] = border ? post : NOT_REACHED;
        if (border) {
            heap_push(d, (FloodPost){ grid.height_m[post], post });
        }
    }
    for (int32_t handled = 0; handled < posts; handled++) {
        FloodPost lowest = heap_pop(d);
        d->order[handled] = lowest.post;
        flood_neighbours(d, grid, lowest);
    }
}

static void flood_neighbours(Drainage *d, HeightGrid grid, FloodPost from) {
    int32_t col = from.post % grid.cols, row = from.post / grid.cols;
    for (int32_t n = 0; n < NEIGHBOURS; n++) {
        int32_t to_col = col + STEP_COL[n], to_row = row + STEP_ROW[n];
        if (to_col < 0 || to_row < 0 || to_col >= grid.cols || to_row >= grid.rows) {
            continue;
        }
        int32_t to = to_col + to_row * grid.cols;
        if (d->downstream[to] != NOT_REACHED) {
            continue;
        }
        d->downstream[to] = from.post;
        grid.height_m[to] =
            filled_height(grid.height_m[to], from, hash_unit(to_col, to_row, FILL_SALT));
        heap_push(d, (FloodPost){ grid.height_m[to], to });
    }
}

/* Holes in the sea bed stay. Land may border on sea below it, so it needs no filling there. */
static float filled_height(float height_m, FloodPost from, float unevenness) {
    if (from.height_m < 0) {
        return height_m;
    }
    return fmaxf(height_m, from.height_m + FILL_RISE_M * (0.5f + unevenness));
}

static void sum_catchments(Drainage *d, HeightGrid grid) {
    const int32_t posts = grid.cols * grid.rows;
    for (int32_t post = 0; post < posts; post++) {
        d->catchment_m2[post] = grid.spacing_m * grid.spacing_m;
    }
    for (int32_t i = posts - 1; i >= 0; i--) {
        int32_t post = d->order[i], to = d->downstream[post];
        if (to != post) {
            d->catchment_m2[to] += d->catchment_m2[post];
        }
    }
}

/* Stream power: dh/dt = uplift - k sqrt(catchment) * slope. Written for the height at the end of
 * the round, and solved from the sea upwards, the post below is already known: no step is too
 * long, and a post never ends below the one it drains to. */
static void cut_rivers(const Drainage *d, HeightGrid grid, const RiverErosion *erosion) {
    const int32_t posts = grid.cols * grid.rows;
    float *height = grid.height_m;
    for (int32_t i = 0; i < posts; i++) {
        int32_t post = d->order[i], to = d->downstream[post];
        if (height[post] < 0 || to == post) {
            continue;
        }
        int32_t apart = abs(post - to);
        bool diagonal = apart != 1 && apart != grid.cols;
        float run_m = diagonal ? grid.spacing_m * DIAGONAL : grid.spacing_m;
        float cut =
            erosion->incision * sqrtf(d->catchment_m2[post] + erosion->hillslope_m2) / run_m;
        float raised = height[post] + (erosion->uplift_m ? erosion->uplift_m[post] : 0);
        height[post] = (raised + cut * fmaxf(height[to], 0)) / (1 + cut);
    }
}

/* a binary heap with the lowest post on top */
static void heap_push(Drainage *d, FloodPost item) {
    int32_t slot = d->heap_count++;
    while (slot > 0) {
        int32_t above = (slot - 1) / 2;
        if (d->heap[above].height_m <= item.height_m) {
            break;
        }
        d->heap[slot] = d->heap[above];
        slot = above;
    }
    d->heap[slot] = item;
}

static FloodPost heap_pop(Drainage *d) {
    FloodPost lowest = d->heap[0], moved = d->heap[--d->heap_count];
    int32_t slot = 0;
    for (int32_t below = 1; below < d->heap_count; below = 2 * slot + 1) {
        if (below + 1 < d->heap_count && d->heap[below + 1].height_m < d->heap[below].height_m) {
            below++;
        }
        if (d->heap[below].height_m >= moved.height_m) {
            break;
        }
        d->heap[slot] = d->heap[below];
        slot = below;
    }
    d->heap[slot] = moved;
    return lowest;
}
