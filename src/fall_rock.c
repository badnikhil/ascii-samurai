#include "fall_rock.h"

#include <string.h>

#include "fnv.h"
#include "hash.h"

#define ROW_M (FALL_COLUMN_M * 0.8660254f)
#define CORNER_M (FALL_COLUMN_M * 0.5773503f) /* from the middle to a corner */
#define BENDS_M (0.17f * FALL_COLUMN_M)       /* no two columns have the same outline */
#define SALT_BEND 0x62617361u
#define SALT_COLUMN 0x6c740000u
#define BEHIND_M 3.0f     /* so far behind the face there are columns: the slope of the land is under them */
#define BEFORE_M 1.5f     /* so far before it stand those that broke off */
#define FOOT_DEEP_M 1.2f  /* under the pool */
#define ROUND_M 0.34f     /* of a column as a post */
#define CAVE_CHEEK_M 0.75f /* columns that stand at both sides of the cave, before the slope of the land */
#define COLS 40           /* of the net, each way from the lip */

static void add_column(FallRock *rock, const Waterfall *fall, const Terrain *t, int32_t col,
                       int32_t row);
static Vec2 middle_of(int32_t col, int32_t row);
static Vec2 corner_of(int32_t col, int32_t row, int32_t corner);
static float rim_height(const Waterfall *fall, const Terrain *t, Vec2 local, float before_m);
static float broken_top(const Waterfall *fall, Vec2 local, float before_m, uint32_t bits,
                        float rim_m);
static float ledge_top(const Waterfall *fall, Vec2 local, float before_m, uint32_t bits);

void fall_rock_make(FallRock *rock, const Waterfall *fall, const Terrain *t) {
    memset(rock, 0, sizeof *rock);
    rock->hash = FNV1A_OFFSET_BASIS;
    if (!fall->is_there) {
        return;
    }
    for (int32_t row = -COLS; row <= COLS; row++) {
        for (int32_t col = -COLS; col <= COLS; col++) {
            add_column(rock, fall, t, col, row);
        }
    }
    for (int32_t i = 0; i < rock->count; i++) {
        const FallColumn *column = &rock->columns[i];
        rock->hash = fnv1a_bytes(rock->hash, column->corner, sizeof column->corner);
        rock->hash = fnv1a_bytes(rock->hash, &column->foot_m, sizeof column->foot_m);
        rock->hash = fnv1a_bytes(rock->hash, &column->top_m, sizeof column->top_m);
    }
}

static void add_column(FallRock *rock, const Waterfall *fall, const Terrain *t, int32_t col,
                       int32_t row) {
    const Vec2 local = middle_of(col, row);
    const uint32_t bits = hash2_u32(col, row, SALT_COLUMN);
    const bool is_cave = fabsf(local.y) < FALL_CAVE_HALF_M - CAVE_CHEEK_M && local.x < 3;
    /* the face itself is not even */
    const float before_m =
        waterfall_before_face_m(local) + 0.5f * (unit_from_u32(hash_u32(bits)) - 0.5f);
    if (before_m < -BEHIND_M - (is_cave ? FALL_CAVE_M : 0) || before_m > BEFORE_M ||
        local.x > FALL_WALLS_M + 0.5f || rock->count == FALL_COLUMNS_MAX) {
        return;
    }
    const float rim_m = rim_height(fall, t, local, before_m);
    const float foot_m = fall->level_m - FOOT_DEEP_M;
    FallColumn column = { .bits = bits, .col = col, .row = row, .foot_m = foot_m, .top_m = rim_m };
    if (before_m > 0) {
        column.top_m = broken_top(fall, local, before_m, bits, rim_m);
    } else if (is_cave && before_m > -FALL_CAVE_M) {
        column.foot_m = fall->level_m + FALL_CAVE_HIGH_M + 0.7f * (unit_from_u32(bits) - 0.4f);
    }
    if (column.top_m < fall->level_m - 0.3f) {
        return;
    }
    column.at = waterfall_world(fall, local);
    for (int32_t i = 0; i < FALL_CORNERS; i++) {
        column.corner[i] = waterfall_world(fall, corner_of(col, row, i));
    }
    rock->columns[rock->count++] = column;
}

static Vec2 middle_of(int32_t col, int32_t row) {
    const float shift = (row & 1) ? 0.5f : 0.0f;
    return (Vec2){ ((float)col + shift) * FALL_COLUMN_M, (float)row * ROW_M };
}

/* Three columns share a corner, and all three bend it the same way: so nothing gapes between
 * them. */
static Vec2 corner_of(int32_t col, int32_t row, int32_t corner) {
    const float turn = PI_F / 6 + PI_F / 3 * (float)corner;
    const Vec2 middle = middle_of(col, row);
    const Vec2 at = { middle.x + CORNER_M * cosf(turn), middle.y + CORNER_M * sinf(turn) };
    const int32_t x = floor_to_i32(at.x / (FALL_COLUMN_M / 2) + 0.5f);
    const int32_t y = floor_to_i32(at.y / (CORNER_M / 2) + 0.5f);
    return (Vec2){ at.x + 2 * BENDS_M * (hash_unit(x, y, SALT_BEND) - 0.5f),
                   at.y + 2 * BENDS_M * (hash_unit(x, y, SALT_BEND + 1) - 0.5f) };
}

/* how high the land is behind the face there; under the stream it is the lip */
static float rim_height(const Waterfall *fall, const Terrain *t, Vec2 local, float before_m) {
    const uint32_t own = hash2_u32(floor_to_i32(local.x * 8), floor_to_i32(local.y * 8), SALT_BEND);
    const float uneven = unit_from_u32(own) - 0.5f;
    const float beside_m = fabsf(local.y) - FALL_LIP_HALF_M;
    const Vec2 out = vec2_norm((Vec2){ fminf(local.x - 6.3f, 0), local.y });
    const float back_m = fmaxf(before_m + BEHIND_M + 0.4f, 0);
    const Vec2 at = waterfall_world(fall, vec2_add(local, vec2_scale(out, back_m)));
    const float land_m = terrain_height(t, at.x, at.y) + 0.10f + 0.35f * uneven;
    const float bed_m = fall->lip.z + 0.07f * uneven;
    /* farther back earth lies over them, and only some come out of it */
    const float under_m = 0.55f * clampf(-1.1f - before_m, 0, 1) * (0.4f + 1.4f * fabsf(uneven));
    if (local.x > 3) {
        return land_m - under_m;
    }
    return lerpf(bed_m, fmaxf(land_m - under_m, bed_m + 0.3f), clampf(beside_m / 0.7f, 0, 1));
}

/* those that broke off: the farther out, the lower */
static float broken_top(const Waterfall *fall, Vec2 local, float before_m, uint32_t bits,
                        float rim_m) {
    const float any = unit_from_u32(hash_u32(bits ^ 77u));
    if (fabsf(local.y) < FALL_LIP_HALF_M + 0.35f && local.x < 3) {
        return ledge_top(fall, local, before_m, bits);
    }
    const float left = 1 - before_m / BEFORE_M;
    const float share = left * left * (0.35f + 0.75f * any);
    return fall->level_m + fminf(share * (rim_m - fall->level_m), rim_m - fall->level_m - 0.4f);
}

/* two of them stand out of the face under the water, and part it */
static float ledge_top(const Waterfall *fall, Vec2 local, float before_m, uint32_t bits) {
    const float uneven = 0.5f * (unit_from_u32(bits) - 0.5f);
    if (fabsf(local.y - 1.25f) < 0.62f && before_m < 0.95f) {
        return fall->level_m + 0.60f * fall->high_m - 0.5f * before_m + uneven;
    }
    if (fabsf(local.y + 1.75f) < 0.55f && before_m < 0.80f) {
        return fall->level_m + 0.33f * fall->high_m - 0.4f * before_m + uneven;
    }
    return fall->level_m - 1;
}

void fall_rock_add_colliders(const FallRock *rock, Colliders *colliders) {
    for (int32_t i = 0; i < rock->count; i++) {
        const FallColumn *column = &rock->columns[i];
        const Shape post =
            shape_post((Vec3){ column->at.x, column->at.y, column->foot_m }, ROUND_M,
                       column->top_m - column->foot_m);
        (void)colliders_add(colliders, &post, &SURFACE_STONE);
    }
}

const FallColumn *fall_rock_at(const FallRock *rock, Vec2 at_m) {
    const FallColumn *near = NULL;
    float near_m2 = 0.36f * FALL_COLUMN_M * FALL_COLUMN_M;
    for (int32_t i = 0; i < rock->count; i++) {
        const Vec2 off = vec2_sub(rock->columns[i].at, at_m);
        if (vec2_dot(off, off) < near_m2) {
            near_m2 = vec2_dot(off, off);
            near = &rock->columns[i];
        }
    }
    return near;
}
