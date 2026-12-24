#include "look_fall.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "hash.h"

#define NET 128 /* columns and rows of the net that may be asked for a neighbour */
#define CRACK_M 0.012f
#define SALT_WAY 0x666f616du
#define SPREADS_MPS 1.15f /* how fast the water runs away from the foot of the fall */
#define SPREADS_M 1.5f    /* half of that is left so far out */
#define TURNS_MPS 0.42f   /* of the two eddies beside the way of the stream */
#define STREAM_MPS 0.55f
#define WALL_M 0.8f /* so near the shore the water goes along it */
#define SHOWN_FLOW_MPS 0.8f
#define POOL_ENDS_M 6.4f /* there the picture has a river; before it a mirror with foam on it */

typedef struct {
    LookFall *out;
    const Waterfall *fall;
    const FallRock *rock;
    int16_t at[NET * NET]; /* index + 1 of the column at a place of the net */
} RockCut;

static bool make_room(LookFall *out);
static void cut_rock(RockCut *cut);
static const FallColumn *neighbour(const RockCut *cut, const FallColumn *column, int32_t side);
static void add_top(RockCut *cut, const FallColumn *column, float height_m, float up);
static void add_side(RockCut *cut, const FallColumn *column, int32_t side);
static void add_vertex(RockCut *cut, FallVertex vertex);
static Vec3 corner_at(const RockCut *cut, const FallColumn *column, int32_t corner, float z);
static void lay_ways(LookFall *out, const Waterfall *fall, const Vec2 foot);

void look_fall_collect(LookFall *out, const Waterfall *fall, const FallRock *rock) {
    if (out->made_of == rock->hash) {
        return;
    }
    out->made_of = rock->hash;
    out->is_there = fall->is_there && make_room(out);
    out->rock_count = 0;
    if (!out->is_there) {
        return;
    }
    RockCut *cut = calloc(1, sizeof *cut);
    if (!cut) {
        fprintf(stderr, "look: out of memory for the rock of the waterfall\n");
        out->is_there = false;
        return;
    }
    cut->out = out;
    cut->fall = fall;
    cut->rock = rock;
    cut_rock(cut);
    free(cut);
    lay_ways(out, fall, (Vec2){ 1.9f, 0 });
}

void look_fall_free(LookFall *fall) {
    free(fall->rock);
    free(fall->pool);
    *fall = (LookFall){ 0 };
}

static bool make_room(LookFall *out) {
    if (!out->rock) {
        out->rock = malloc(LOOK_FALL_VERTICES * sizeof *out->rock);
    }
    if (!out->pool) {
        out->pool = malloc(POOL_WAYS * POOL_MOMENTS * sizeof *out->pool);
    }
    if (!out->rock || !out->pool) {
        fprintf(stderr, "look: out of memory for the waterfall\n");
        return false;
    }
    return true;
}

static void cut_rock(RockCut *cut) {
    const FallRock *rock = cut->rock;
    for (int32_t i = 0; i < rock->count; i++) {
        const FallColumn *column = &rock->columns[i];
        cut->at[column->col + NET / 2 + (column->row + NET / 2) * NET] = (int16_t)(i + 1);
    }
    for (int32_t i = 0; i < rock->count; i++) {
        const FallColumn *column = &rock->columns[i];
        add_top(cut, column, column->top_m, 1);
        for (int32_t side = 0; side < FALL_CORNERS; side++) {
            add_side(cut, column, side);
        }
    }
}

/* side i lies between corner i and the next; corner 0 is at 30 degrees */
static const FallColumn *neighbour(const RockCut *cut, const FallColumn *column, int32_t side) {
    static const int32_t ROW[FALL_CORNERS] = { 1, 1, 0, -1, -1, 0 };
    static const int32_t EVEN[FALL_CORNERS] = { 0, -1, -1, -1, 0, 1 };
    static const int32_t ODD[FALL_CORNERS] = { 1, 0, -1, 0, 1, 1 };
    const int32_t row = column->row + ROW[side];
    const int32_t col = column->col + ((column->row & 1) ? ODD : EVEN)[side];
    const int32_t index = cut->at[col + NET / 2 + (row + NET / 2) * NET];
    return index > 0 ? &cut->rock->columns[index - 1] : NULL;
}

static void add_top(RockCut *cut, const FallColumn *column, float height_m, float up) {
    const Vec3 middle = { column->at.x - cut->fall->lip.x, column->at.y - cut->fall->lip.y,
                          height_m - cut->fall->lip.z };
    for (int32_t i = 0; i < FALL_CORNERS; i++) {
        const Vec3 a = corner_at(cut, column, i, height_m);
        const Vec3 b = corner_at(cut, column, (i + 1) % FALL_CORNERS, height_m);
        const Vec3 along = vec3_norm(vec3_sub(b, a));
        const float long_m = vec3_len(vec3_sub(b, a));
        const Vec3 in = vec3_sub(middle, a);
        const float over_m = vec3_dot(in, along);
        const float deep_m = vec3_len(vec3_sub(in, vec3_scale(along, over_m)));
        /* no top is quite level */
        const float lean_x = 0.16f * (unit_from_u32(hash_u32(column->bits ^ 3u)) - 0.5f);
        const float lean_y = 0.16f * (unit_from_u32(hash_u32(column->bits ^ 5u)) - 0.5f);
        const Vec3 normal = vec3_norm((Vec3){ lean_x, lean_y, up });
        const Vec2 size = { long_m, 0 };
        add_vertex(cut, (FallVertex){ a, normal, { 0, 0 }, size, column->bits });
        add_vertex(cut, (FallVertex){ b, normal, { long_m, 0 }, size, column->bits });
        add_vertex(cut, (FallVertex){ middle, normal, { over_m, deep_m }, size, column->bits });
    }
}

/* only as much of it as stands free, and only if it can turn to the camera */
static void add_side(RockCut *cut, const FallColumn *column, int32_t side) {
    const Vec3 a = corner_at(cut, column, side, 0);
    const Vec3 b = corner_at(cut, column, (side + 1) % FALL_CORNERS, 0);
    const Vec3 along = vec3_sub(b, a);
    const Vec3 normal = vec3_norm((Vec3){ along.y, -along.x, 0 });
    const FallColumn *next = neighbour(cut, column, side);
    float low_m = column->foot_m;
    if (next && next->foot_m <= column->foot_m + 0.01f) {
        low_m = fmaxf(low_m, next->top_m - 0.02f);
    }
    if (low_m >= column->top_m - 0.005f) {
        return;
    }
    const float wide_m = vec3_len(along), high_m = column->top_m - low_m;
    const float top = column->top_m - cut->fall->lip.z, low = low_m - cut->fall->lip.z;
    const Vec2 size = { wide_m, high_m };
    const FallVertex corners[4] = {
        { { a.x, a.y, top }, normal, { 0, 0 }, size, column->bits + (uint32_t)side },
        { { b.x, b.y, top }, normal, { wide_m, 0 }, size, column->bits + (uint32_t)side },
        { { b.x, b.y, low }, normal, { wide_m, high_m }, size, column->bits + (uint32_t)side },
        { { a.x, a.y, low }, normal, { 0, high_m }, size, column->bits + (uint32_t)side }
    };
    static const int32_t ORDER[6] = { 0, 1, 2, 0, 2, 3 };
    for (int32_t i = 0; i < 6; i++) {
        add_vertex(cut, corners[ORDER[i]]);
    }
}

static void add_vertex(RockCut *cut, FallVertex vertex) {
    if (cut->out->rock_count < LOOK_FALL_VERTICES) {
        cut->out->rock[cut->out->rock_count++] = vertex;
    }
}

/* a crack lies between two columns */
static Vec3 corner_at(const RockCut *cut, const FallColumn *column, int32_t corner, float z) {
    const Vec2 in = vec2_sub(column->at, column->corner[corner]);
    const Vec2 at = vec2_add(column->corner[corner], vec2_scale(vec2_norm(in), CRACK_M));
    return (Vec3){ at.x - cut->fall->lip.x, at.y - cut->fall->lip.y, z - cut->fall->lip.z };
}

/* Away from the foot of the fall on all sides, less the farther out; back along both shores in two
 * eddies; and out with the stream. Along the shore, never through it. */
Vec2 look_fall_current(const Waterfall *fall, Vec2 local) {
    (void)fall;
    const Vec2 off = { local.x - 1.9f, local.y * 0.75f }; /* the foot is broader than long */
    const float far_m = vec2_len(off);
    const float out = SPREADS_MPS * far_m / (0.4f + far_m) / (1 + far_m * far_m / (SPREADS_M * SPREADS_M));
    Vec2 way = vec2_scale(vec2_norm(off), out);
    const float x = (local.x - FALL_POOL_AT_M) / FALL_POOL_LONG_M, y = local.y / FALL_POOL_WIDE_M;
    /* two eddies that turn against each other: down the middle, back at the sides */
    const float in = fmaxf(1 - x * x - y * y, 0);
    way.x += TURNS_MPS * in * (1 - 5.0f * y * y);
    way.y += TURNS_MPS * in * 3.2f * x * y;
    /* the way out */
    const float down = clampf((local.x - 4.2f) / 3.0f, 0, 1);
    const float middle = expf(-local.y * local.y / 3.2f);
    way.x += STREAM_MPS * down * middle;
    way.y -= 0.35f * down * local.y / (1 + fabsf(local.y));
    const float inside = waterfall_in_pool(local) * FALL_POOL_LONG_M;
    const bool is_mouth = local.x > 5.6f && fabsf(local.y) < 1.6f;
    if (inside < WALL_M && !is_mouth) {
        const Vec2 wall = vec2_norm((Vec2){ x / FALL_POOL_LONG_M, y / FALL_POOL_WIDE_M });
        const float into = vec2_dot(way, wall);
        const float share = clampf(1 - inside / WALL_M, 0, 1);
        way = into > 0 ? vec2_sub(way, vec2_scale(wall, into * share)) : way;
    }
    return way;
}

static void lay_ways(LookFall *out, const Waterfall *fall, const Vec2 foot) {
    const Vec2 lip = { fall->lip.x, fall->lip.y };
    for (int32_t way = 0; way < POOL_WAYS; way++) {
        const float turn = TAU_F * (float)way / POOL_WAYS;
        const float far = 0.25f + 0.75f * hash_unit(way, 0, SALT_WAY);
        Vec2 at = { foot.x + 0.55f * far * cosf(turn), 2.3f * far * sinf(turn) };
        for (int32_t moment = 0; moment < POOL_MOMENTS; moment++) {
            const Vec2 mps = look_fall_current(fall, at);
            const Vec2 world = vec2_sub(waterfall_world(fall, at), lip);
            const Vec2 going = vec2_sub(waterfall_world(fall, vec2_add(at, mps)),
                                        waterfall_world(fall, at));
            out->pool[moment + way * POOL_MOMENTS] = (PoolMoment){ world, going };
            for (int32_t step = 0; step < 5; step++) {
                at = vec2_add(at, vec2_scale(look_fall_current(fall, at), POOL_MOMENT_S / 5));
            }
        }
    }
}

void look_fall_wet_land(LookLand *land, const Waterfall *fall, const Terrain *t) {
    if (!fall->is_there || !land->water) {
        return;
    }
    const int32_t reach = 110;
    const int32_t x0 = (int32_t)fmaxf(fall->lip.x - (float)reach, 0);
    const int32_t y0 = (int32_t)fmaxf(fall->lip.y - (float)reach, 0);
    for (int32_t y = y0; y < land->rows && (float)y < fall->lip.y + (float)reach; y++) {
        for (int32_t x = x0; x < land->cols && (float)x < fall->lip.x + (float)reach; x++) {
            const Vec2 at = { (float)x, (float)y };
            float level_m;
            Vec2 mps;
            if (!waterfall_level_at(fall, at, &level_m)) {
                continue;
            }
            const Vec2 local = waterfall_local(fall, at);
            const bool is_pool = local.x > 0 && local.x < POOL_ENDS_M;
            mps = vec2_scale(waterfall_way_at(fall, at), is_pool ? 0 : SHOWN_FLOW_MPS);
            if (local.x < 0.5f && t->height[x + y * t->posts_x] < fall->lip.z - 0.6f) {
                level_m = fall->level_m; /* the foot of the rock behind the water */
            }
            LookWater *water = &land->water[x + y * land->cols];
            const float depth_m = level_m - t->height[x + y * t->posts_x];
            water->depth = (int16_t)(clampf(depth_m / LOOK_DEEP_M, -1, 1) * INT16_MAX);
            water->flow_x = (int16_t)(clampf(mps.x / LOOK_FAST_MPS, -1, 1) * INT16_MAX);
            water->flow_y = (int16_t)(clampf(mps.y / LOOK_FAST_MPS, -1, 1) * INT16_MAX);
            water->way = 0;
        }
    }
}
