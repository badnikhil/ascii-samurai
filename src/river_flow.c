#include "river_flow.h"

#include "land_survey.h"
#include "river_pool.h"
#include "water_beds.h"

#define DOWNSTREAM_POSTS 6 /* the way and the fall of a river are taken over so many */
#define BROOK_DEPTH_M 0.08f /* for its speed alone */
#define MANNING_N 0.040f    /* s/m^(1/3): a natural stream with stones (Chow 1959) */
#define SLOWEST_MPS 0.15f
#define FASTEST_MPS 1.0f /* a mark must not leave the squares round its own, in land.glsl */
/* Half as much as its cross-section would ask for: the middle of the stream runs on through a pool
 * as a jet does, and she is in the middle. Taste. */
#define POOL_SLOWS 0.4f
#define CARRIES_POSTS 4

static int32_t next_downstream(const Terrain *t, int32_t post);

/* Manning's formula for a broad stream: from its depth and its fall */
Vec2 river_flow_from(const Terrain *t, int32_t post) {
    int32_t end = post;
    for (int32_t i = 0; i < DOWNSTREAM_POSTS; i++) {
        end = next_downstream(t, end);
    }
    const Vec2 way = { (float)(end % t->posts_x - post % t->posts_x),
                       (float)(end / t->posts_x - post / t->posts_x) };
    const float far_m = vec2_len(way);
    if (far_m <= 0) {
        return (Vec2){ 0, 0 };
    }
    const Vec2 at = { (float)(post % t->posts_x), (float)(post / t->posts_x) };
    const float deeper_m = river_pool_deeper_m(t, at);
    const float bed_m = t->height[post] + deeper_m; /* where the river has scoured no pool */
    const Vec2 ends = { (float)(end % t->posts_x), (float)(end / t->posts_x) };
    const float fall = fmaxf(bed_m - t->height[end] - river_pool_deeper_m(t, ends), 0) / far_m;
    const float depth_m = fmaxf(river_level_m(t, at) - bed_m, BROOK_DEPTH_M);
    const float mps = cbrtf(depth_m * depth_m) * sqrtf(fall) / MANNING_N;
    const float slowed = 1 + POOL_SLOWS * deeper_m / depth_m;
    return vec2_scale(way, clampf(mps, SLOWEST_MPS, FASTEST_MPS) / (slowed * far_m));
}

/* the neighbour through which more water runs than here; the post itself at the mouth */
static int32_t next_downstream(const Terrain *t, int32_t post) {
    const int32_t x = post % t->posts_x, y = post / t->posts_x;
    int32_t next = post;
    for (int32_t i = 0; i < 9; i++) {
        const int32_t col = x + i % 3 - 1, row = y + i / 3 - 1, there = col + row * t->posts_x;
        if (col >= 0 && row >= 0 && col < t->posts_x && row < t->posts_y &&
            t->catchment[there] > t->catchment[next]) {
            next = there;
        }
    }
    return next;
}

Vec2 river_flow_near(const Terrain *t, Vec2 at_m) {
    const int32_t col = (int32_t)(at_m.x + 0.5f), row = (int32_t)(at_m.y + 0.5f);
    Vec2 sum = { 0, 0 };
    float weight = 0;
    for (int32_t y = row - CARRIES_POSTS; y <= row + CARRIES_POSTS && t->catchment; y++) {
        for (int32_t x = col - CARRIES_POSTS; x <= col + CARRIES_POSTS; x++) {
            const int32_t post = x + y * t->posts_x;
            if (x < 0 || y < 0 || x >= t->posts_x || y >= t->posts_y ||
                terrain_post_root_m(t, post) < RIVER_ROOT_M ||
                river_level_m(t, (Vec2){ (float)x, (float)y }) <= t->sea_level_m) {
                continue;
            }
            const Vec2 off = { (float)x - at_m.x, (float)y - at_m.y };
            const float w = 1 / (1 + vec2_dot(off, off));
            sum = vec2_add(sum, vec2_scale(river_flow_from(t, post), w));
            weight += w;
        }
    }
    return weight > 0 ? vec2_scale(sum, 1 / weight) : sum;
}
