#include "terrain.h"

#include <stdio.h>
#include <stdlib.h>

#include "fnv.h"

bool terrain_init(Terrain *t, int32_t posts_x, int32_t posts_y) {
    *t = (Terrain){ 0 };
    if (posts_x < TERRAIN_MIN_POSTS || posts_y < TERRAIN_MIN_POSTS) {
        fprintf(stderr, "terrain: %dx%d posts is below the minimum of %d per axis\n", posts_x,
                posts_y, TERRAIN_MIN_POSTS);
        return false;
    }
    t->height = calloc((size_t)posts_x * (size_t)posts_y, sizeof *t->height);
    if (!t->height) {
        fprintf(stderr, "terrain: cannot allocate %dx%d posts\n", posts_x, posts_y);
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
    t->posts_hash = fnv1a_bytes(FNV1A_OFFSET_BASIS, t->height, posts * sizeof *t->height);
}

uint32_t terrain_hash(const Terrain *t) {
    uint32_t hash = fnv1a_bytes(FNV1A_OFFSET_BASIS, &t->posts_x, sizeof t->posts_x);
    hash = fnv1a_bytes(hash, &t->posts_y, sizeof t->posts_y);
    hash = fnv1a_bytes(hash, &t->sea_level_m, sizeof t->sea_level_m);
    return fnv1a_bytes(hash, &t->posts_hash, sizeof t->posts_hash);
}
