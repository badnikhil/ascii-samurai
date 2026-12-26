#include "river_pool.h"

#include "water_beds.h"

#define DEEPER_M 1.45f
#define LEAST_ROOT_M 140.0f /* a smaller one would not fill it */
#define OVER_SEA_M 0.1f     /* the bed of the pool stays so far above the sea */
#define WIDER_M 4.5f        /* on each side, in the middle */
#define BANK_SLOPE 0.25f
#define BANKS_POSTS 12 /* from the line to where the land is as it was, at most */
#define FREEBOARD_M 0.08f
#define REACH_POSTS 28 /* from the middle to the last bank */
#define SIDE_POSTS (2 * REACH_POSTS + 1)
#define FREE_OF_PLACES_M 30.0f
#define FREE_OF_PATHS_M 24.0f
#define FREE_OF_FALL_M 90.0f
#define STEEP_COSTS_M 400.0f /* of the root, for each metre that the reach falls by a metre */
#define MOST_FALL_M 0.9f     /* from one end to the other */
#define HIGH_BANK_M 3.0f
#define HIGH_COSTS 30.0f /* of the root, for each metre that the land stands over the water */

static float score_at(const Terrain *t, const Biomes *biomes, const Waterfall *fall, Vec2 at_m);
static bool is_free(const Biomes *biomes, const Waterfall *fall, Vec2 at_m);
static void dig(Terrain *t, Biomes *biomes);

static bool is_river(const Terrain *t, int32_t post) {
    return terrain_post_root_m(t, post) >= RIVER_ROOT_M;
}

void river_pool_make(Terrain *t, Biomes *biomes, const Waterfall *fall) {
    if (!t->catchment || !biomes->biome) {
        return;
    }
    float best = 0;
    for (int32_t y = REACH_POSTS; y < t->posts_y - REACH_POSTS; y++) {
        for (int32_t x = REACH_POSTS; x < t->posts_x - REACH_POSTS; x++) {
            const Vec2 at_m = { (float)x, (float)y };
            const bool may_be = terrain_post_root_m(t, x + y * t->posts_x) >= LEAST_ROOT_M;
            const float score = may_be ? score_at(t, biomes, fall, at_m) : 0;
            if (score > best) {
                best = score;
                t->pool.at_m = at_m;
            }
        }
    }
    if (best > 0) {
        t->pool.deep_m = DEEPER_M;
        dig(t, biomes);
        terrain_update_height_bounds(t);
    }
}

/* the larger the river and the more level the reach, the better; 0: not there */
static float score_at(const Terrain *t, const Biomes *biomes, const Waterfall *fall, Vec2 at_m) {
    const int32_t post = (int32_t)at_m.x + (int32_t)at_m.y * t->posts_x;
    if (t->height[post] - DEEPER_M < t->sea_level_m + OVER_SEA_M || !is_free(biomes, fall, at_m)) {
        return 0;
    }
    const float level_m = river_level_m(t, at_m);
    float lowest_m = level_m, highest_m = level_m, bank_m = level_m;
    const int32_t reach = (int32_t)RIVER_POOL_HALF_M;
    for (int32_t y = -reach; y <= reach; y++) {
        for (int32_t x = -reach; x <= reach; x++) {
            const int32_t there = post + x + y * t->posts_x;
            bank_m = fmaxf(bank_m, x * x + y * y < 100 ? t->height[there] : bank_m);
            if (is_river(t, there) && x * x + y * y <= reach * reach) {
                const float here_m = t->height[there] + level_m - t->height[post];
                lowest_m = fminf(lowest_m, here_m);
                highest_m = fmaxf(highest_m, here_m);
            }
        }
    }
    const float falls_m = highest_m - lowest_m;
    if (falls_m > MOST_FALL_M || bank_m - level_m > HIGH_BANK_M) {
        return 0;
    }
    const float costs =
        STEEP_COSTS_M * falls_m / (2 * (float)reach) + HIGH_COSTS * (bank_m - level_m);
    return fmaxf(terrain_post_root_m(t, post) - costs, 0);
}

static bool is_free(const Biomes *biomes, const Waterfall *fall, Vec2 at_m) {
    if (fall->is_there &&
        vec2_len(vec2_sub(at_m, (Vec2){ fall->lip.x, fall->lip.y })) < FREE_OF_FALL_M) {
        return false;
    }
    for (int32_t i = 0; i < PLACE_COUNT; i++) {
        const NamedPlace *place = &biomes->places[i];
        if (vec2_len(vec2_sub(at_m, place->at_m)) < place->radius_m + FREE_OF_PLACES_M) {
            return false;
        }
    }
    const PathSpan last = biomes->paths[PLACE_COUNT - 1];
    for (int32_t i = 0; i < last.first + last.count; i++) {
        if (vec2_len(vec2_sub(at_m, biomes->path_points[i])) < FREE_OF_PATHS_M) {
            return false;
        }
    }
    return true;
}

/* Across the river the bed is a hollow round its line. The posts of the line itself go down by
 * river_pool_deeper_m exactly, for river_level_m finds the surface by them. */
static void dig(Terrain *t, Biomes *biomes) {
    static float old_m[SIDE_POSTS * SIDE_POSTS];
    const int32_t x0 = (int32_t)t->pool.at_m.x - REACH_POSTS;
    const int32_t y0 = (int32_t)t->pool.at_m.y - REACH_POSTS;
    for (int32_t i = 0; i < SIDE_POSTS * SIDE_POSTS; i++) {
        old_m[i] = t->height[x0 + i % SIDE_POSTS + (y0 + i / SIDE_POSTS) * t->posts_x];
    }
    for (int32_t i = 0; i < SIDE_POSTS * SIDE_POSTS; i++) {
        const int32_t x = i % SIDE_POSTS, y = i / SIDE_POSTS, reach = BANKS_POSTS;
        float near_m = INFINITY;
        int32_t line = -1; /* the nearest post of it */
        for (int32_t v = y - reach; v <= y + reach; v++) {
            for (int32_t u = x - reach; u <= x + reach; u++) {
                const float far_m = hypotf((float)(u - x), (float)(v - y));
                if (u >= 0 && v >= 0 && u < SIDE_POSTS && v < SIDE_POSTS && far_m < near_m &&
                    is_river(t, x0 + u + (y0 + v) * t->posts_x)) {
                    near_m = far_m;
                    line = u + v * SIDE_POSTS;
                }
            }
        }
        if (line < 0) {
            continue;
        }
        const Vec2 on_line = { (float)(x0 + line % SIDE_POSTS), (float)(y0 + line / SIDE_POSTS) };
        const float deeper_m = river_pool_deeper_m(t, on_line);
        if (deeper_m <= 0) {
            continue;
        }
        const int32_t post = x0 + x + (y0 + y) * t->posts_x;
        const float root_m = terrain_post_root_m(t, (int32_t)on_line.x +
                                                        (int32_t)on_line.y * t->posts_x);
        const float half_m = river_half_width_m(root_m) + WIDER_M * deeper_m / t->pool.deep_m;
        const float depth_m = river_depth_m(root_m), level_m = old_m[line] + depth_m;
        const float in = fmaxf(1 - near_m * near_m / (half_m * half_m), 0);
        /* it begins level at the shore, so that one can walk in */
        const float bed_m = in > 0 ? level_m - (depth_m + deeper_m) * in * sqrtf(in)
                                   : level_m + FREEBOARD_M + BANK_SLOPE * (near_m - half_m);
        t->height[post] = near_m == 0 ? old_m[i] - deeper_m : fminf(old_m[i], bed_m);
        if (in > 0 && biomes->biome[post] != BIOME_BROOK) {
            biomes->biome[post] = BIOME_RIVER;
        }
    }
}
