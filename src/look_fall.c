#include "look_fall.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "hash.h"

#define NET 128 /* columns and rows of the net that may be asked for a neighbour */
#define CRACK_M 0.012f
#define SALT_WAY 0x666f616du
#define FROND_SIGNS 12
#define BEFORE_BASIN_M 6.0f /* towards here hangs what grows on the edges */
#define SPREADS_MPS 1.15f   /* how fast the water runs away from the foot of the fall */
#define SPREADS_M 1.9f      /* half of that is left so far out */
#define TURNS_MPS 0.15f     /* of the two eddies beside the way of the stream */
#define STREAM_MPS 0.55f
#define WALL_M 0.8f         /* so near the shore the water goes along it */
#define HOLLOW_UNDER_M 1.5f /* deeper than any water of the fall */
#define HOLLOW_ENDS_M (FALL_CAVE_M + 2.5f)
#define STONE_OVER_M 0.2f
#define SHOWN_FLOW_MPS 0.8f
#define POOL_ENDS_M 7.4f /* there the picture has a river; before it a mirror with foam on it */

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
static void add_fallen(RockCut *cut, const FallenColumn *piece);
static void plant_on(RockCut *cut, const FallColumn *column);
static void grow_fern(RockCut *cut, const FallColumn *column, uint32_t seed);
static void hang_grass(RockCut *cut, const FallColumn *column, uint32_t seed);
static void find_stones(LookFall *out, const Waterfall *fall, const FallRock *rock);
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
    out->leaf_count = 0;
    for (int32_t i = 0; i < rock->count; i++) {
        plant_on(cut, &rock->columns[i]);
    }
    free(cut);
    find_stones(out, fall, rock);
    lay_ways(out, fall, (Vec2){ 1.8f, 0 });
}

void look_fall_free(LookFall *fall) {
    free(fall->rock);
    free(fall->pool);
    free(fall->leaves);
    *fall = (LookFall){ 0 };
}

static void find_stones(LookFall *out, const Waterfall *fall, const FallRock *rock) {
    memset(out->stones, 0, sizeof out->stones);
    int32_t found = 0;
    for (int32_t i = 0; i < rock->count && found < LOOK_FALL_STONES; i++) {
        const Vec2 local = waterfall_local(fall, rock->columns[i].at);
        const bool is_in_it = fabsf(local.y) < FALL_LIP_HALF_M && local.x < 1 && local.x > -6;
        if (is_in_it && rock->columns[i].top_m > fall->lip.z + STONE_OVER_M) {
            out->stones[found++] = (Vec4){ local.x, local.y, FALL_COLUMN_M / 2, 0 };
        }
    }
}

static bool make_room(LookFall *out) {
    if (!out->rock) {
        out->rock = malloc(LOOK_FALL_VERTICES * sizeof *out->rock);
    }
    if (!out->pool) {
        out->pool = malloc(POOL_WAYS * POOL_MOMENTS * sizeof *out->pool);
    }
    if (!out->leaves) {
        out->leaves = malloc(LOOK_FALL_LEAVES * sizeof *out->leaves);
    }
    if (!out->rock || !out->pool || !out->leaves) {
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
    for (int32_t i = 0; i < FALLEN_COLUMNS; i++) {
        add_fallen(cut, &rock->fallen[i]);
    }
}

/* a prism that lies: six faces and its two broken ends */
static void add_fallen(RockCut *cut, const FallenColumn *piece) {
    const Vec3 along = vec3_norm(vec3_sub(piece->to, piece->from));
    const Vec3 aside = vec3_norm(vec3_cross(along, (Vec3){ 0, 0, 1 }));
    const Vec3 up = vec3_cross(aside, along);
    const float long_m = vec3_len(vec3_sub(piece->to, piece->from));
    const float roll = unit_from_u32(piece->bits);
    Vec3 round[FALL_CORNERS + 1];
    for (int32_t i = 0; i <= FALL_CORNERS; i++) {
        const int32_t corner = i % FALL_CORNERS;
        const float turn = PI_F / 3 * ((float)corner + roll);
        const float wide =
            piece->radius_m * (0.88f + 0.24f * hash_unit(corner, (int32_t)piece->bits, SALT_WAY));
        round[i] =
            vec3_add(vec3_scale(aside, wide * cosf(turn)), vec3_scale(up, wide * sinf(turn)));
    }
    const Vec3 lip = cut->fall->lip;
    const Vec3 from = vec3_sub(piece->from, lip), to = vec3_sub(piece->to, lip);
    for (int32_t i = 0; i < FALL_CORNERS; i++) {
        const Vec3 a = round[i], b = round[i + 1];
        const float wide_m = vec3_len(vec3_sub(b, a));
        const Vec3 out = vec3_norm(vec3_add(a, b));
        const Vec2 size = { wide_m, long_m };
        const uint32_t bits = piece->bits + (uint32_t)i;
        const FallVertex corners[4] = { { vec3_add(from, a), out, { 0, 0 }, size, bits },
                                        { vec3_add(from, b), out, { wide_m, 0 }, size, bits },
                                        { vec3_add(to, b), out, { wide_m, long_m }, size, bits },
                                        { vec3_add(to, a), out, { 0, long_m }, size, bits } };
        static const int32_t ORDER[6] = { 0, 1, 2, 0, 2, 3 };
        for (int32_t k = 0; k < 6; k++) {
            add_vertex(cut, corners[ORDER[k]]);
        }
        for (int32_t end = 0; end < 2; end++) {
            const Vec3 middle = end ? to : from;
            const Vec3 normal = end ? along : vec3_scale(along, -1);
            const Vec2 flat = { wide_m, 0 };
            add_vertex(cut, (FallVertex){ vec3_add(middle, a), normal, { 0, 0 }, flat, bits });
            add_vertex(cut, (FallVertex){ vec3_add(middle, b), normal, { wide_m, 0 }, flat, bits });
            add_vertex(cut,
                       (FallVertex){ middle, normal, { wide_m / 2, wide_m * 0.87f }, flat, bits });
        }
    }
}

static void add_leaf(RockCut *cut, FallLeaf leaf) {
    if (cut->out->leaf_count < LOOK_FALL_LEAVES) {
        cut->out->leaves[cut->out->leaf_count++] = leaf;
    }
}

/* Ferns root in the cracks of tops that stay damp and are not washed; grass hangs over the edges
 * of the upper ones. */
static void plant_on(RockCut *cut, const FallColumn *column) {
    const Vec2 local = waterfall_local(cut->fall, column->at);
    const float beside_m = fabsf(local.y) - FALL_LIP_HALF_M;
    const float up_m = column->top_m - cut->fall->level_m;
    const bool is_in_stream = beside_m < 0.35f && local.x < 3;
    const uint32_t luck = hash_u32(column->bits ^ 0xfe12u);
    if (is_in_stream || up_m < 0.15f || column->foot_m > cut->fall->level_m) {
        return;
    }
    const float before_m = waterfall_before_face_m(local);
    const float damp = clampf(1.1f - beside_m / 9, 0.25f, 1);
    if (unit_from_u32(luck) < 0.34f * damp) {
        grow_fern(cut, column, luck);
    } else if (before_m > -1.4f && before_m < 0.6f && unit_from_u32(luck) < 0.80f) {
        hang_grass(cut, column, luck);
    }
}

/* a rosette of fronds that arch out and hang at their tips; each is a row of signs, the leaflets on
 * both sides shorter towards the tip */
static void grow_fern(RockCut *cut, const FallColumn *column, uint32_t seed) {
    static const char LEAFLETS[] = "vYvwW";
    const float big = 0.30f + 0.34f * unit_from_u32(hash_u32(seed));
    const int32_t fronds = 5 + (int32_t)(seed >> 8 & 3u);
    const Vec2 off = { 0.30f * (unit_from_u32(hash_u32(seed ^ 11u)) - 0.5f),
                       0.30f * (unit_from_u32(hash_u32(seed ^ 13u)) - 0.5f) };
    const Vec3 root = { column->at.x + off.x - cut->fall->lip.x,
                        column->at.y + off.y - cut->fall->lip.y, column->top_m - cut->fall->lip.z };
    for (int32_t frond = 0; frond < fronds; frond++) {
        const uint32_t own = hash_u32(seed + 100u + (uint32_t)frond);
        const float turn = TAU_F * ((float)frond + 0.7f * unit_from_u32(own)) / (float)fronds;
        const float long_m = big * (0.75f + 0.5f * unit_from_u32(hash_u32(own)));
        const Vec2 out = { cosf(turn), sinf(turn) };
        for (int32_t i = 0; i < FROND_SIGNS; i++) {
            const float share = ((float)i + 0.6f) / FROND_SIGNS;
            const float rise = 0.95f * share - 1.15f * share * share;
            const float slope = 0.95f - 2.3f * share;
            const Vec3 at = { root.x + out.x * long_m * share, root.y + out.y * long_m * share,
                              root.z + 0.03f + long_m * rise };
            const Vec3 along = vec3_norm((Vec3){ out.x, out.y, slope });
            const float wide_m = 0.40f * long_m * (1.02f - share) * (0.45f + 1.1f * share);
            const uint32_t glyph = (uint32_t)(LEAFLETS[(own >> (i & 7)) % 5u] - ' ');
            add_leaf(cut, (FallLeaf){
                              at,
                              along,
                              { wide_m, 0.125f * long_m },
                              { share, 0.55f + 0.7f * unit_from_u32(hash_u32(own + (uint32_t)i)) },
                              glyph | (seed << 8) });
        }
    }
}

/* tufts over the edge that is nearest to the pool */
static void hang_grass(RockCut *cut, const FallColumn *column, uint32_t seed) {
    static const char BLADES[] = "/|l)(";
    const Vec2 local = waterfall_local(cut->fall, column->at);
    const Vec2 to_pool = vec2_norm(vec2_sub((Vec2){ BEFORE_BASIN_M, 0 }, local));
    const Vec2 out = vec2_norm(vec2_sub(waterfall_world(cut->fall, vec2_add(local, to_pool)),
                                        waterfall_world(cut->fall, local)));
    const int32_t blades = 10 + (int32_t)(seed >> 9 & 7u);
    for (int32_t blade = 0; blade < blades; blade++) {
        const uint32_t own = hash_u32(seed + 300u + (uint32_t)blade);
        const float aside = 0.56f * (unit_from_u32(own) - 0.5f);
        const float long_m = 0.20f + 0.34f * unit_from_u32(hash_u32(own));
        const Vec3 root = { column->at.x + 0.27f * out.x - aside * out.y - cut->fall->lip.x,
                            column->at.y + 0.27f * out.y + aside * out.x - cut->fall->lip.y,
                            column->top_m - cut->fall->lip.z };
        for (int32_t i = 0; i < 4; i++) {
            const float share = ((float)i + 0.5f) / 4;
            const float over = 0.45f * sinf(1.5f * share) * long_m;
            const float down = long_m * (0.25f * share - 1.15f * share * share);
            const Vec3 at = { root.x + out.x * over, root.y + out.y * over, root.z + 0.03f + down };
            const Vec3 along =
                vec3_norm((Vec3){ 0.5f * out.x, 0.5f * out.y, 0.25f - 2.3f * share });
            add_leaf(cut, (FallLeaf){ at,
                                      along,
                                      { 0.040f, 0.36f * long_m },
                                      { share, 0.5f + 0.8f * unit_from_u32(hash_u32(own ^ 9u)) },
                                      (uint32_t)(BLADES[own % 5u] - ' ') | (seed << 8) });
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
    low_m = fmaxf(low_m, cut->fall->level_m - 0.25f); /* no more of it is seen under water */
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
    const float out =
        SPREADS_MPS * far_m / (0.4f + far_m) / (1 + far_m * far_m / (SPREADS_M * SPREADS_M));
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
        const float far = 0.1f + 0.9f * hash_unit(way, 0, SALT_WAY);
        Vec2 at = { foot.x + 1.05f * far * cosf(turn) - 0.10f, 2.8f * far * sinf(turn) };
        for (int32_t moment = 0; moment < POOL_MOMENTS; moment++) {
            const Vec2 mps = look_fall_current(fall, at);
            const Vec2 world = vec2_sub(waterfall_world(fall, at), lip);
            const Vec2 going =
                vec2_sub(waterfall_world(fall, vec2_add(at, mps)), waterfall_world(fall, at));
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
            /* where nothing flows wild_land.glsl lays no stones: they would shine in the hollow */
            const bool is_still = local.x > -HOLLOW_ENDS_M && local.x < POOL_ENDS_M;
            mps = vec2_scale(waterfall_way_at(fall, at), is_still ? 0 : SHOWN_FLOW_MPS);
            LookWater *water = &land->water[x + y * land->cols];
            const float over_m = level_m - t->height[x + y * t->posts_x];
            /* the step of the land under the columns: over it there is rock, not water */
            const float depth_m = over_m < HOLLOW_UNDER_M ? over_m : -LOOK_DEEP_M;
            water->depth = (int16_t)(clampf(depth_m / LOOK_DEEP_M, -1, 1) * INT16_MAX);
            water->flow_x = (int16_t)(clampf(mps.x / LOOK_FAST_MPS, -1, 1) * INT16_MAX);
            water->flow_y = (int16_t)(clampf(mps.y / LOOK_FAST_MPS, -1, 1) * INT16_MAX);
            water->way = 0;
        }
    }
}
