#include "terrain.h"

#include <stdio.h>
#include <stdlib.h>

#include "fnv.h"

static void update_coarse(Terrain *t);
static float mean_round(const Terrain *t, int32_t coarse_x, int32_t coarse_y);
static int32_t edge_post(int32_t post, int32_t posts);

bool terrain_init(Terrain *t, int32_t posts_x, int32_t posts_y) {
    *t = (Terrain){ 0 };
    if (posts_x < TERRAIN_MIN_POSTS || posts_y < TERRAIN_MIN_POSTS) {
        fprintf(stderr, "terrain: %dx%d posts is below the minimum of %d per axis\n", posts_x,
                posts_y, TERRAIN_MIN_POSTS);
        return false;
    }
    t->coarse_x = (posts_x - 1) / TERRAIN_COARSE_M + 2; /* one more to the east and the north */
    t->coarse_y = (posts_y - 1) / TERRAIN_COARSE_M + 2;
    t->height = calloc((size_t)posts_x * (size_t)posts_y, sizeof *t->height);
    t->coarse = calloc((size_t)t->coarse_x * (size_t)t->coarse_y, sizeof *t->coarse);
    if (!t->height || !t->coarse) {
        fprintf(stderr, "terrain: cannot allocate %dx%d posts\n", posts_x, posts_y);
        terrain_shutdown(t);
        return false;
    }
    t->sea_level_m = TERRAIN_NO_SEA;
    t->posts_x = posts_x;
    t->posts_y = posts_y;
    t->last_x_m = (float)posts_x - TERRAIN_EDGE_INSET_M;
    t->last_y_m = (float)posts_y - TERRAIN_EDGE_INSET_M;
    terrain_update_height_bounds(t);
    return true;
}

void terrain_shutdown(Terrain *t) {
    free(t->height);
    free(t->coarse);
    free(t->catchment);
    *t = (Terrain){ 0 };
}

bool terrain_add_catchments(Terrain *t) {
    t->catchment = calloc((size_t)t->posts_x * (size_t)t->posts_y, sizeof *t->catchment);
    if (!t->catchment) {
        fprintf(stderr, "terrain: cannot allocate the catchments of %dx%d posts\n", t->posts_x,
                t->posts_y);
    }
    return t->catchment != NULL;
}

void terrain_add_hill(Terrain *t, Vec2 centre_m, float height_m, float radius_m) {
    float two_sigma_sq = 2 * radius_m * radius_m;
    float *post = t->height;
    for (int32_t y = 0; y < t->posts_y; y++) {
        for (int32_t x = 0; x < t->posts_x; x++) {
            float dx = (float)x - centre_m.x, dy = (float)y - centre_m.y;
            *post++ += height_m * expf(-(dx * dx + dy * dy) / two_sigma_sq);
        }
    }
    terrain_update_height_bounds(t);
}

void terrain_update_height_bounds(Terrain *t) {
    size_t posts = (size_t)t->posts_x * (size_t)t->posts_y;
    t->min_height_m = t->height[0];
    t->max_height_m = t->height[0];
    for (size_t i = 1; i < posts; i++) {
        t->min_height_m = fminf(t->min_height_m, t->height[i]);
        t->max_height_m = fmaxf(t->max_height_m, t->height[i]);
    }
    update_coarse(t);
    t->posts_hash = fnv1a_bytes(FNV1A_OFFSET_BASIS, t->height, posts * sizeof *t->height);
}

static void update_coarse(Terrain *t) {
    for (int32_t iy = 0; iy < t->coarse_y; iy++) {
        for (int32_t ix = 0; ix < t->coarse_x; ix++) {
            t->coarse[ix + iy * t->coarse_x] = mean_round(t, ix, iy);
        }
    }
}

/* of the posts in the square round a coarse post; at the border of those that there are */
static float mean_round(const Terrain *t, int32_t coarse_x, int32_t coarse_y) {
    const int32_t half = TERRAIN_COARSE_M / 2;
    const int32_t x0 = edge_post(coarse_x * TERRAIN_COARSE_M - half, t->posts_x);
    const int32_t x1 = edge_post(coarse_x * TERRAIN_COARSE_M + half, t->posts_x);
    const int32_t y0 = edge_post(coarse_y * TERRAIN_COARSE_M - half, t->posts_y);
    const int32_t y1 = edge_post(coarse_y * TERRAIN_COARSE_M + half, t->posts_y);
    float sum = 0;
    for (int32_t y = y0; y <= y1; y++) {
        for (int32_t x = x0; x <= x1; x++) {
            sum += t->height[x + (ptrdiff_t)y * t->posts_x];
        }
    }
    return sum / (float)((x1 - x0 + 1) * (y1 - y0 + 1));
}

static int32_t edge_post(int32_t post, int32_t posts) {
    return post < 0 ? 0 : post < posts ? post : posts - 1;
}

uint32_t terrain_hash(const Terrain *t) {
    uint32_t hash = fnv1a_bytes(FNV1A_OFFSET_BASIS, &t->posts_x, sizeof t->posts_x);
    hash = fnv1a_bytes(hash, &t->posts_y, sizeof t->posts_y);
    hash = fnv1a_bytes(hash, &t->sea_level_m, sizeof t->sea_level_m);
    return fnv1a_bytes(hash, &t->posts_hash, sizeof t->posts_hash);
}
