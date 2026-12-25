#include "fall_site.h"

#include <math.h>

#include "land_survey.h"

/* which places are fit */
#define LEAST_ROOT_M 48.0f /* of the catchment: a stream that always runs */
#define MOST_ROOT_M 170.0f
#define LEAST_HIGH_M 7.0f
#define MOST_HIGH_M 7.5f
#define HIGH_STEP_M 0.25f
#define FAR_MOST_M 330.0f /* from the village */
#define FAR_LEAST_M 70.0f
#define CLEAR_OF_PLACES_M 12.0f
/* The camera never turns: it looks this way over the ground, and a fall that does not come towards
 * it is seen from behind. */
#define SEEN_FROM_X (-0.5f)
#define SEEN_FROM_Y (-0.8660254f)
#define FACES_LEAST 0.94f
#define TRIES_APART_M 12.0f /* a place next to a bad one is as bad */

static bool is_refused(const FallRefused *refused, Vec2 at);
static FallSite rate_site(const Terrain *t, const Biomes *biomes, int32_t post, float high_m);
static float walls_at(const Terrain *t, const FallSite *site);
static bool is_near_a_place(const Biomes *biomes, Vec2 lip);
static bool crosses_a_path(const Biomes *biomes, const FallSite *site, Vec2 lip, float long_m);

FallSite fall_site_best(const Terrain *t, const Biomes *biomes, const FallRefused *refused) {
    FallSite best = { 0 };
    for (int32_t post = 0; post < t->posts_x * t->posts_y; post++) {
        const float root_m = terrain_post_root_m(t, post);
        const Vec2 off = vec2_sub(fall_site_place(t, post), biomes->places[PLACE_VILLAGE].at_m);
        const float far_m = vec2_len(off);
        if (root_m < LEAST_ROOT_M || root_m > MOST_ROOT_M || far_m > FAR_MOST_M ||
            far_m < FAR_LEAST_M || is_refused(refused, fall_site_place(t, post))) {
            continue;
        }
        for (float high_m = LEAST_HIGH_M; high_m <= MOST_HIGH_M; high_m += HIGH_STEP_M) {
            const FallSite site = rate_site(t, biomes, post, high_m);
            best = site.score > best.score ? site : best;
        }
    }
    return best;
}

static bool is_refused(const FallRefused *refused, Vec2 at) {
    for (int32_t i = 0; i < refused->count; i++) {
        if (vec2_len(vec2_sub(at, refused->lip[i])) < TRIES_APART_M) {
            return true;
        }
    }
    return false;
}

/* score 0: not fit. A short gorge, a high fall, one that comes towards the camera, near the
 * village. */
static FallSite rate_site(const Terrain *t, const Biomes *biomes, int32_t post, float high_m) {
    FallSite site = { .post = post, .high_m = high_m };
    const Vec2 lip = fall_site_place(t, post);
    const float lip_m = t->height[post], pool_m = lip_m - high_m;
    if (pool_m < t->sea_level_m + 1.5f) {
        return site;
    }
    int32_t here = post;
    float along_m = 0;
    bool has_way = false, meets = false;
    while (along_m < FALL_GORGE_MOST_M && !meets) {
        const int32_t next = fall_site_downstream(t, here);
        if (next == here) {
            return site;
        }
        along_m += vec2_len(vec2_sub(fall_site_place(t, next), fall_site_place(t, here)));
        here = next;
        if (!has_way && along_m >= FALL_WAY_OVER_M) {
            has_way = true;
            site.way = vec2_norm(vec2_sub(fall_site_place(t, here), lip));
        }
        meets = t->height[here] < pool_m - FALL_STREAM_DEEP_M - FALL_STREAM_FALLS * along_m;
    }
    const float faces = site.way.x * SEEN_FROM_X + site.way.y * SEEN_FROM_Y;
    if (!meets || !has_way || faces < FACES_LEAST) {
        return site;
    }
    if (is_near_a_place(biomes, lip) || crosses_a_path(biomes, &site, lip, along_m)) {
        return site;
    }
    const float far_m = vec2_len(vec2_sub(lip, biomes->places[PLACE_VILLAGE].at_m));
    site.score = 10 + 1.2f * high_m - 0.06f * along_m + 30 * (faces - 1) +
                 0.8f * walls_at(t, &site) - 0.012f * far_m + 0.02f * terrain_post_root_m(t, post);
    return site;
}

/* rock on both sides of the lip, metres: a fall in the open has no walls */
static float walls_at(const Terrain *t, const FallSite *site) {
    const Vec2 lip = fall_site_place(t, site->post), left = { -site->way.y, site->way.x };
    float walls_m = 0;
    for (int32_t side = -1; side <= 1; side += 2) {
        const Vec2 at = vec2_add(lip, vec2_scale(left, (float)side * FALL_BASIN_WIDE_M));
        walls_m += clampf(terrain_height(t, at.x, at.y) - t->height[site->post], -2, 2);
    }
    return walls_m;
}

static bool is_near_a_place(const Biomes *biomes, Vec2 lip) {
    for (int32_t place = 0; place < PLACE_COUNT; place++) {
        const NamedPlace *named = &biomes->places[place];
        const float radius_m =
            place == PLACE_VILLAGE || place == PLACE_FOREST ? named->radius_m : 0;
        if (vec2_len(vec2_sub(named->at_m, lip)) <
            radius_m + CLEAR_OF_PLACES_M + FALL_BASIN_WIDE_M) {
            return true;
        }
    }
    return false;
}

/* the gorge keeps off the paths; its lower end is no deeper than any bed, and may meet one */
static bool crosses_a_path(const Biomes *biomes, const FallSite *site, Vec2 lip, float long_m) {
    const PathSpan last = biomes->paths[PLACE_COUNT - 1];
    for (int32_t i = 0; i < last.first + last.count; i++) {
        const Vec2 off = vec2_sub(biomes->path_points[i], lip);
        const float down_m = vec2_dot(off, site->way);
        const float beside_m = off.y * site->way.x - off.x * site->way.y;
        if (down_m > -FALL_ABOVE_M && down_m < 0.8f * long_m &&
            fabsf(beside_m) < FALL_BASIN_WIDE_M + 5) {
            return true;
        }
    }
    return false;
}

Vec2 fall_site_place(const Terrain *t, int32_t post) {
    return (Vec2){ (float)(post % t->posts_x), (float)(post / t->posts_x) };
}

int32_t fall_site_downstream(const Terrain *t, int32_t post) {
    const int32_t x = post % t->posts_x, y = post / t->posts_x;
    int32_t next = post;
    for (int32_t i = 0; i < 9; i++) {
        const int32_t col = x + i % 3 - 1, row = y + i / 3 - 1, there = col + row * t->posts_x;
        if (col >= 0 && row >= 0 && col < t->posts_x && row < t->posts_y &&
            (t->catchment[there] > t->catchment[next] ||
             (t->catchment[there] == t->catchment[next] && t->height[there] < t->height[next]))) {
            next = there;
        }
    }
    return next;
}

int32_t fall_site_upstream(const Terrain *t, int32_t post) {
    const int32_t x = post % t->posts_x, y = post / t->posts_x;
    int32_t from = post;
    for (int32_t i = 0; i < 9; i++) {
        const int32_t col = x + i % 3 - 1, row = y + i / 3 - 1, there = col + row * t->posts_x;
        const bool is_above = col >= 0 && row >= 0 && col < t->posts_x && row < t->posts_y &&
                              t->catchment[there] <= t->catchment[post] &&
                              t->height[there] > t->height[post];
        if (is_above && (from == post || t->catchment[there] > t->catchment[from])) {
            from = there;
        }
    }
    return from;
}
