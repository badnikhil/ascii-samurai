#include "river_pool.h"

#include "water_beds.h"

#define DEEPER_M 1.45f
#define HALF_M 17.0f     /* from its middle to where the river is as it was */
#define SHALLOWS_M 0.08f /* water no deeper than this is as deep as the ground says ... */
#define MIDDLE_M 0.42f   /* ... and from here on all of it is the pool */
#define LEAST_ROOT_M 140.0f /* a smaller river would not fill it */
#define RIVER_IS_M 0.5f     /* its own bed is above the sea */
#define EDGE_POSTS 28       /* of the map */
#define FREE_OF_PLACES_M 30.0f
#define FREE_OF_PATHS_M 24.0f
#define FREE_OF_FALL_M 90.0f
#define STEEP_COSTS_M 400.0f /* of the root, for each metre that the reach falls by a metre */
#define MOST_FALL_M 0.9f     /* from one end to the other */
#define HIGH_BANK_M 3.0f
#define HIGH_COSTS 30.0f /* of the root, for each metre that the land stands over the water */

static float score_at(const Terrain *t, const Biomes *biomes, const Waterfall *fall, Vec2 at_m);
static bool is_free(const Biomes *biomes, const Waterfall *fall, Vec2 at_m);

static bool is_river(const Terrain *t, int32_t post) {
    return terrain_post_root_m(t, post) >= RIVER_ROOT_M;
}

RiverPool river_pool_find(MappedLand land, const Waterfall *fall) {
    const Terrain *t = land.terrain;
    RiverPool pool = { 0 };
    float best = 0;
    for (int32_t y = EDGE_POSTS; y < t->posts_y - EDGE_POSTS && t->catchment; y++) {
        for (int32_t x = EDGE_POSTS; x < t->posts_x - EDGE_POSTS && land.biomes->biome; x++) {
            const Vec2 at_m = { (float)x, (float)y };
            const bool may_be = terrain_post_root_m(t, x + y * t->posts_x) >= LEAST_ROOT_M;
            const float score = may_be ? score_at(t, land.biomes, fall, at_m) : 0;
            if (score > best) {
                best = score;
                pool = (RiverPool){ at_m, DEEPER_M };
            }
        }
    }
    return pool;
}

float river_pool_deeper_m(const RiverPool *pool, const Terrain *t, Vec2 at_m) {
    const Vec2 off = vec2_scale(vec2_sub(at_m, pool->at_m), 1 / HALF_M);
    const float along = 1 - vec2_dot(off, off);
    if (pool->deep_m <= 0 || along <= 0) {
        return 0;
    }
    const float depth_m = river_level_m(t, at_m) - terrain_height(t, at_m.x, at_m.y);
    return pool->deep_m * fminf(2 * along, 1) * smoothf(SHALLOWS_M, MIDDLE_M, depth_m);
}

/* the larger the river and the more level the reach, the better; 0: not there */
static float score_at(const Terrain *t, const Biomes *biomes, const Waterfall *fall, Vec2 at_m) {
    const int32_t post = (int32_t)at_m.x + (int32_t)at_m.y * t->posts_x;
    const float level_m = river_level_m(t, at_m);
    if (level_m - RIVER_IS_M < t->sea_level_m || !is_free(biomes, fall, at_m)) {
        return 0;
    }
    float lowest_m = level_m, highest_m = level_m, bank_m = level_m;
    const int32_t reach = (int32_t)HALF_M;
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

