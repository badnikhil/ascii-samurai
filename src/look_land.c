#include "look_land.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ground_sheet.h"
#include "land_survey.h"
#include "vec.h"
#include "water_beds.h"

#define OTHER_WATER_M 3.0f /* so far over or under her it is the other end of a waterfall */
#define NO_ASIDE \
    0x80008000u       /* bits for ground_place_at: exactly here; the shader frays the borders */
#define WATER_REACH 7 /* posts: past the banks of the widest river (water_beds.c) */
#define FLOW_REACH 4  /* posts: so far the current of the middle carries the sides along */
#define DOWNSTREAM_POSTS 6 /* the way and the fall of a river are taken over so many */
#define MOUTH_POSTS 14     /* from the sea: so far up a river its surface comes down to it */
#define MOUTH_STEP_M 0.05f /* that much is left where they meet */
#define MOUTH_SLOPE 0.05f
#define MOUTH_DEPTH_M 0.12f /* over its bed, at least */
#define BROOK_DEPTH_M 0.08f /* for its speed alone */
#define MANNING_N 0.040f    /* s/m^(1/3): a natural stream with stones (Chow 1959) */
#define SLOWEST_MPS 0.15f
#define FASTEST_MPS 1.0f /* a mark must not leave the squares round its own, in land.glsl */

typedef struct {
    LookLand *out;
    MappedLand from;
    Vec3 *flow; /* m/s, at the posts in the middle of rivers and brooks; else 0. z: how much lower
                   than river_level_m the water stands there, metres */
} Survey;

static bool is_same(const LookLand *out, MappedLand land);
static bool make_room(LookLand *out, const Terrain *t);
static void lay_ground(LookLand *out, MappedLand land);
static void lay_ways(LookLand *out);
static void lay_water(const Survey *survey);
static bool is_stream(const Terrain *t, int32_t post);
static Vec2 flow_from(const Terrain *t, int32_t post);
static int32_t next_downstream(const Terrain *t, int32_t post);
static float drop_at_mouth(const Terrain *t, int32_t post);
static void lay_round(const Survey *survey, int32_t middle, int32_t reach);
static LookWater water_at(const Survey *survey, int32_t x, int32_t y);
static float level_at(MappedLand land, int32_t x, int32_t y);
static Vec3 flow_round(const Survey *survey, int32_t x, int32_t y, int32_t reach);
static int16_t part_code(float value, float whole);

void look_land_collect(LookLand *out, MappedLand land) {
    if (is_same(out, land)) {
        return;
    }
    const Terrain *t = land.terrain;
    out->height = t->height;
    out->posts_hash = t->posts_hash;
    out->biomes_hash = biomes_hash(land.biomes);
    out->pond_level_m = land.biomes->pond_level_m;
    out->made++;
    if (!make_room(out, t)) {
        return;
    }
    lay_ground(out, land);
    lay_ways(out);
    if (!land.biomes->biome || !t->catchment) {
        return;
    }
    const size_t posts = (size_t)t->posts_x * (size_t)t->posts_y;
    const Survey survey = { out, land, calloc(posts, sizeof *survey.flow) };
    if (!survey.flow) {
        fprintf(stderr, "look: out of memory, no fresh water\n");
        return;
    }
    lay_water(&survey);
    free(survey.flow);
}

void look_land_free(LookLand *land) {
    free(land->ground);
    free(land->water);
    *land = (LookLand){ 0 };
}

bool look_land_level_near(const LookLand *land, Vec3 at_m, float *out_level_m) {
    const int32_t reach = (int32_t)LOOK_MIRROR_M;
    const int32_t col = floor_to_i32(at_m.x + 0.5f), row = floor_to_i32(at_m.y + 0.5f);
    float sum = 0, weight = 0;
    for (int32_t y = row - reach; y <= row + reach && land->water; y++) {
        for (int32_t x = col - reach; x <= col + reach; x++) {
            if (x < 0 || y < 0 || x >= land->cols || y >= land->rows) {
                continue;
            }
            const int32_t post = x + y * land->cols;
            const float depth_m = (float)land->water[post].depth * (LOOK_DEEP_M / INT16_MAX);
            const Vec2 way = { (float)x - at_m.x, (float)y - at_m.y };
            const float near = 1 - vec2_dot(way, way) / (LOOK_MIRROR_M * LOOK_MIRROR_M);
            const float level_m = land->height[post] + depth_m;
            if (depth_m > 0 && near > 0 && fabsf(level_m - at_m.z) < OTHER_WATER_M) {
                const float w = near * near * near * near; /* the nearest water counts most */
                sum += w * level_m;
                weight += w;
            }
        }
    }
    *out_level_m = weight > 0 ? sum / weight : 0;
    return weight > 0;
}

bool look_land_has_water_within(const LookLand *land, Vec2 at_m, float reach_m) {
    const int32_t x0 = floor_to_i32(at_m.x - reach_m), x1 = floor_to_i32(at_m.x + reach_m) + 1;
    const int32_t y0 = floor_to_i32(at_m.y - reach_m), y1 = floor_to_i32(at_m.y + reach_m) + 1;
    for (int32_t y = y0 > 0 ? y0 : 0; y <= y1 && y < land->rows && land->water; y++) {
        for (int32_t x = x0 > 0 ? x0 : 0; x <= x1 && x < land->cols; x++) {
            if (land->water[x + y * land->cols].depth > 0) {
                return true;
            }
        }
    }
    return false;
}

static bool is_same(const LookLand *out, MappedLand land) {
    return out->made > 0 && out->height == land.terrain->height &&
           out->posts_hash == land.terrain->posts_hash &&
           out->biomes_hash == biomes_hash(land.biomes);
}

static bool make_room(LookLand *out, const Terrain *t) {
    const size_t posts = (size_t)t->posts_x * (size_t)t->posts_y;
    free(out->ground);
    free(out->water);
    out->ground = malloc(posts * sizeof *out->ground);
    out->water = malloc(posts * sizeof *out->water);
    out->cols = t->posts_x;
    out->rows = t->posts_y;
    if (!out->ground || !out->water) {
        fprintf(stderr, "look: out of memory for the ground\n");
        free(out->ground);
        free(out->water);
        out->ground = NULL;
        out->water = NULL;
        return false;
    }
    for (size_t post = 0; post < posts; post++) {
        out->water[post] = (LookWater){ -INT16_MAX, 0, 0, 0 };
    }
    return true;
}

static void lay_ground(LookLand *out, MappedLand land) {
    for (int32_t post = 0; post < out->cols * out->rows; post++) {
        const Vec2 at = { (float)(post % out->cols), (float)(post / out->cols) };
        out->ground[post] = (uint8_t)ground_material_at(ground_place_at(land, at, NO_ASIDE));
    }
}

/* the share of trodden posts round each; those near it count most */
static void lay_ways(LookLand *out) {
    static const float WEIGHT[5] = { 1 / 16.0f, 4 / 16.0f, 6 / 16.0f, 4 / 16.0f, 1 / 16.0f };
    for (int32_t y = 2; y < out->rows - 2; y++) {
        for (int32_t x = 2; x < out->cols - 2; x++) {
            float sum = 0;
            for (int32_t i = 0; i < 25; i++) {
                const int32_t post = x + i % 5 - 2 + (y + i / 5 - 2) * out->cols;
                sum += out->ground[post] == GROUND_TRODDEN ? WEIGHT[i % 5] * WEIGHT[i / 5] : 0;
            }
            out->water[x + y * out->cols].way = part_code(-sum, 1);
        }
    }
}

/* PERF: only round streams and the pond is the level asked for: 60 000 posts, not a million */
static void lay_water(const Survey *survey) {
    const Terrain *t = survey->from.terrain;
    const int32_t posts = t->posts_x * t->posts_y;
    for (int32_t post = 0; post < posts; post++) {
        if (is_stream(t, post)) {
            const Vec2 flow = flow_from(t, post);
            survey->flow[post] = (Vec3){ flow.x, flow.y, drop_at_mouth(t, post) };
        }
    }
    for (int32_t post = 0; post < posts; post++) {
        if (is_stream(t, post)) {
            lay_round(survey, post, WATER_REACH);
        } else if (survey->from.biomes->biome[post] == BIOME_POND) {
            lay_round(survey, post, 1);
        }
    }
}

/* The middle of a river or of a brook. Near the shore a river has its bed below the level of the
 * sea; it ends where its surface has come down to that. */
static bool is_stream(const Terrain *t, int32_t post) {
    if (terrain_post_root_m(t, post) < RIVER_ROOT_M / 2) {
        return false;
    }
    const Vec2 at = { (float)(post % t->posts_x), (float)(post / t->posts_x) };
    return t->height[post] >= t->sea_level_m || river_level_m(t, at) > t->sea_level_m;
}

/* Manning's formula for a broad stream: from its depth and its fall */
static Vec2 flow_from(const Terrain *t, int32_t post) {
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
    const float fall = fmaxf(t->height[post] - t->height[end], 0) / far_m;
    const float depth_m = fmaxf(river_level_m(t, at) - t->height[post], BROOK_DEPTH_M);
    const float mps = cbrtf(depth_m * depth_m) * sqrtf(fall) / MANNING_N;
    return vec2_scale(way, clampf(mps, SLOWEST_MPS, FASTEST_MPS) / far_m);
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

/* River_level_m keeps a river as deep as ever up to its last post, half a metre over the sea. It
 * runs out over the beach instead. */
static float drop_at_mouth(const Terrain *t, int32_t post) {
    const int32_t x = post % t->posts_x, y = post / t->posts_x;
    const float level_m = river_level_m(t, (Vec2){ (float)x, (float)y });
    if (level_m > t->sea_level_m + MOUTH_STEP_M + MOUTH_SLOPE * MOUTH_POSTS) {
        return 0;
    }
    float to_sea_m = INFINITY;
    for (int32_t row = y - MOUTH_POSTS; row <= y + MOUTH_POSTS; row++) {
        for (int32_t col = x - MOUTH_POSTS; col <= x + MOUTH_POSTS; col++) {
            const float far_m = hypotf((float)(col - x), (float)(row - y));
            if (col >= 0 && row >= 0 && col < t->posts_x && row < t->posts_y && far_m < to_sea_m &&
                t->height[col + row * t->posts_x] < t->sea_level_m &&
                river_level_m(t, (Vec2){ (float)col, (float)row }) <= t->sea_level_m) {
                to_sea_m = far_m;
            }
        }
    }
    const float wanted_m = t->sea_level_m + MOUTH_STEP_M + MOUTH_SLOPE * to_sea_m;
    return fmaxf(level_m - fmaxf(wanted_m, t->height[post] + MOUTH_DEPTH_M), 0);
}

static void lay_round(const Survey *survey, int32_t middle, int32_t reach) {
    const Terrain *t = survey->from.terrain;
    const int32_t col = middle % t->posts_x, row = middle / t->posts_x;
    for (int32_t y = row - reach; y <= row + reach; y++) {
        for (int32_t x = col - reach; x <= col + reach; x++) {
            if (x < 0 || y < 0 || x >= t->posts_x || y >= t->posts_y) {
                continue;
            }
            LookWater *water = survey->out->water + x + (ptrdiff_t)y * t->posts_x;
            if (water->depth == -INT16_MAX) { /* not yet */
                *water = water_at(survey, x, y);
            }
        }
    }
}

static LookWater water_at(const Survey *survey, int32_t x, int32_t y) {
    const Terrain *t = survey->from.terrain;
    const int32_t post = x + y * t->posts_x;
    const float level_m = level_at(survey->from, x, y);
    const bool is_pond = level_m == survey->from.biomes->pond_level_m; /* with its shore */
    Vec3 flow = { 0, 0, 0 };
    if (!is_pond) {
        flow = flow_round(survey, x, y, FLOW_REACH);
        if (flow.x == 0 && flow.y == 0) { /* the far side of a broad one: it does not stand */
            flow = flow_round(survey, x, y, WATER_REACH + 1);
        }
    }
    const float depth_m = fmaxf(level_m - flow.z, t->sea_level_m) - t->height[post];
    const bool is_brook = !is_pond && is_stream(t, post);
    return (LookWater){ part_code(depth_m, LOOK_DEEP_M), part_code(flow.x, LOOK_FAST_MPS),
                        part_code(flow.y, LOOK_FAST_MPS),
                        is_brook ? INT16_MAX : survey->out->water[post].way };
}

/* The pond's level goes on to the posts all round it, so that the ground makes the shore. */
static float level_at(MappedLand land, int32_t x, int32_t y) {
    for (int32_t i = 0; i < 9; i++) {
        const float col = (float)(x + i % 3 - 1), row = (float)(y + i / 3 - 1);
        if (biomes_at(land.biomes, col, row) == BIOME_POND) {
            return land.biomes->pond_level_m;
        }
    }
    return river_level_m(land.terrain, (Vec2){ (float)x, (float)y });
}

static Vec3 flow_round(const Survey *survey, int32_t x, int32_t y, int32_t reach) {
    const Terrain *t = survey->from.terrain;
    Vec3 sum = { 0, 0, 0 };
    float weight = 0;
    for (int32_t row = y - reach; row <= y + reach; row++) {
        for (int32_t col = x - reach; col <= x + reach; col++) {
            const int32_t post = col + row * t->posts_x;
            if (col < 0 || row < 0 || col >= t->posts_x || row >= t->posts_y ||
                (survey->flow[post].x == 0 && survey->flow[post].y == 0)) {
                continue;
            }
            const float to_x = (float)(col - x), to_y = (float)(row - y);
            const float w = 1 / (1 + to_x * to_x + to_y * to_y);
            sum = vec3_add(sum, vec3_scale(survey->flow[post], w));
            weight += w;
        }
    }
    return weight > 0 ? vec3_scale(sum, 1 / weight) : sum;
}

static int16_t part_code(float value, float whole) {
    return (int16_t)(clampf(value / whole, -1, 1) * INT16_MAX);
}

float look_carried_m(float foot_m, float level_m) {
    const float chest_m = 1.1f; /* over the soles; her head and shoulders stay in sight */
    return fmaxf(level_m - chest_m - foot_m, 0);
}
