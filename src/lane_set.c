#include "lane_set.h"

#include <math.h>

#include "hash.h"

#define ROUND 16
#define EAVE_UP_M 2.75f
#define RIDGE_UP_M 4.35f
#define EAVE_OUT_M 0.55f
#define FLOOR_UP_M 0.45f
#define WALL_UP_M 2.70f
#define ROOF_COLS 13
#define ROOF_ROWS 6
#define DOORS 5
#define CLOUDS 9
#define SIGN_TALL_M 0.074f      /* of the pine's letters: 10 pixels from the usual distance */
#define SIGN_TURN_RAD 0.24f     /* no letter is turned further than this */
#define CLOUD_DEEP 0.62f        /* its measure away from the eye against its breadth */
#define SPRAY_INSIDE_M 0.14f    /* half its dark, which lies so far behind it */
#define SLANT_RAD 0.43f         /* of a / in the font */
#define LOOK_YAW_RAD (PI_F / 3) /* stones carry their letters upright for this camera */
#define LOOK_DOWN_RAD 0.84f

static const Vec2 CELL = { 0.066f, 0.115f }, FINE = { 0.045f, 0.075f },
                  ROCK_CELL = { 0.060f, 0.105f };

const Vec4 LANE_STONES[LANE_FLAGS] = {
    { -7.6f, -0.9f, 0.42f, 0.30f }, { -6.7f, -0.55f, 0.36f, 0.33f }, { -5.8f, -0.7f, 0.45f, 0.30f },
    { -4.8f, -0.3f, 0.38f, 0.30f }, { -3.9f, 0.1f, 0.44f, 0.34f },   { -3.0f, 0.15f, 0.36f, 0.28f },
    { -2.1f, 0.5f, 0.42f, 0.33f },  { -1.2f, 0.45f, 0.36f, 0.30f },  { -1.9f, 1.35f, 0.50f, 0.30f },
    { -0.2f, 0.75f, 0.42f, 0.28f }, { 0.85f, 0.9f, 0.38f, 0.33f },   { 1.95f, 1.35f, 0.42f, 0.30f },
    { 3.0f, 1.9f, 0.36f, 0.30f },
};
const Vec3 LANE_PINE_M = { 4.7f, 0.3f, 0 }, LANE_LANTERN_M = { 2.55f, 0.15f, 0 };

static void add_sheet(LookSet *set, const Vec3 corners[4], uint8_t stuff, Vec2 cell);
static void add_box(LookSet *set, Vec3 low, Vec3 high, uint8_t stuff);
static void add_house(LookSet *set);
static void add_roof(LookSet *set, float eave_y, float ridge_y);
static void add_doors(LookSet *set);
static void add_turned(LookSet *set, Vec3 foot, const Vec2 *profile, int32_t rows, int32_t cols,
                       uint8_t stuff);
static void add_stone_lantern(LookSet *set);
static void add_paper_lantern(LookSet *set, Vec3 at);
static void add_rock(LookSet *set, Vec3 at, Vec3 half_m, uint32_t seed);
static Vec3 over(Vec3 v, Vec3 by);
static void add_flag(LookSet *set, Vec4 stone, uint32_t seed);
static void add_pine(LookSet *set);
static void add_wood(LookSet *set, const Vec3 *along, const float *thick_m, int32_t rows,
                     uint32_t seed);
static void add_bark(LookSet *set, const Vec3 *along, const float *thick_m, int32_t rows,
                     uint32_t seed);
static void add_cushion(LookSet *set, Vec3 middle, Vec2 half_m, uint32_t seed);
static void add_cloud(LookSet *set, Vec3 middle, Vec2 half_m, uint32_t seed);
static void add_spray(LookSet *set, Vec3 middle, Vec3 normal, float leaning, float light,
                      uint32_t seed);
static void add_sign(LookSet *set, const MeshLetter *sign, char letter, float turn_rad);
static Vec3 to_eye(void);
static Vec3 picture_right(void);
static bool meets_ball(Vec3 aside, Vec3 half_m, Vec3 *out_at);
static void add_lamp(LookSet *set, Vec3 at, float strength);

void lane_dress(LookSet *set) {
    const Vec2 at = LANE_AT_M;
    set->at = (Vec3){ at.x, at.y, 0 };
    set->pond = (Vec4){ 0.75f, -2.2f, 3.4f, 1.95f };
    add_house(set);
    add_stone_lantern(set);
    add_paper_lantern(set, (Vec3){ -3.75f, 2.0f, 2.05f });
    add_paper_lantern(set, (Vec3){ 0.15f, 2.0f, 2.05f });
    for (int32_t i = 0; i < LANE_FLAGS; i++) {
        add_flag(set, LANE_STONES[i], 900 + (uint32_t)i);
    }
    add_rock(set, (Vec3){ 4.35f, -1.35f, 0.10f }, (Vec3){ 0.62f, 0.45f, 0.48f }, 1);
    add_rock(set, (Vec3){ 3.65f, -0.70f, 0.05f }, (Vec3){ 0.34f, 0.28f, 0.26f }, 2);
    add_rock(set, (Vec3){ -2.05f, -2.60f, 0.06f }, (Vec3){ 0.40f, 0.34f, 0.30f }, 3);
    add_rock(set, (Vec3){ -1.45f, -3.45f, 0.04f }, (Vec3){ 0.26f, 0.24f, 0.18f }, 4);
    add_rock(set, (Vec3){ 2.60f, -4.10f, 0.06f }, (Vec3){ 0.52f, 0.36f, 0.34f }, 5);
    add_pine(set);
}

static void add_lamp(LookSet *set, Vec3 at, float strength) {
    if (set->lamp_count < LOOK_LAMPS) {
        set->lamps[set->lamp_count++] = (Vec4){ at.x, at.y, at.z, strength };
    }
}

/* corners: above left, above right, below left, below right, as seen from outside */
static void add_sheet(LookSet *set, const Vec3 corners[4], uint8_t stuff, Vec2 cell) {
    const MeshNet net = {
        corners, 2, 2, false, stuff, MESH_KEPT + (uint32_t)set->mesh.letter_count
    };
    mesh_add_net(&set->mesh, &net);
    mesh_add_letters(&set->mesh, &net, cell);
}

/* the south side, the west side and the top: the others are never seen, yet they cast shadows */
static void add_box(LookSet *set, Vec3 low, Vec3 high, uint8_t stuff) {
    const Vec3 south[4] = { { low.x, low.y, high.z },
                            { high.x, low.y, high.z },
                            { low.x, low.y, low.z },
                            { high.x, low.y, low.z } };
    const Vec3 west[4] = { { low.x, high.y, high.z },
                           { low.x, low.y, high.z },
                           { low.x, high.y, low.z },
                           { low.x, low.y, low.z } };
    const Vec3 top[4] = { { low.x, high.y, high.z },
                          { high.x, high.y, high.z },
                          { low.x, low.y, high.z },
                          { high.x, low.y, high.z } };
    add_sheet(set, south, stuff, CELL);
    add_sheet(set, west, stuff, CELL);
    add_sheet(set, top, stuff, CELL);
}

static void add_house(LookSet *set) {
    const float west = LANE_HOUSE_WEST_M, east = LANE_HOUSE_EAST_M;
    const float south = LANE_HOUSE_SOUTH_M, north = LANE_HOUSE_NORTH_M;
    const float middle = 0.5f * (south + north);
    add_box(set, (Vec3){ west, south - LANE_DECK_M, FLOOR_UP_M - 0.08f },
            (Vec3){ east, south, FLOOR_UP_M }, THING_PLANK);
    add_box(set, (Vec3){ -2.35f, south - LANE_DECK_M - 0.4f, 0 },
            (Vec3){ -1.35f, south - LANE_DECK_M, 0.22f }, THING_STONE);
    const Vec3 end[4] = { { west, north, WALL_UP_M },
                          { west, south, WALL_UP_M },
                          { west, north, 0 },
                          { west, south, 0 } };
    add_sheet(set, end, THING_PLANK, CELL);
    const Vec3 gable[4] = { { west, middle + 0.02f, RIDGE_UP_M - 0.2f },
                            { west, middle - 0.02f, RIDGE_UP_M - 0.2f },
                            { west, north, WALL_UP_M },
                            { west, south, WALL_UP_M } };
    add_sheet(set, gable, THING_PLANK, CELL);
    add_doors(set);
    add_roof(set, south - EAVE_OUT_M, middle);
    add_roof(set, north + EAVE_OUT_M, middle);
    for (int32_t i = 0; i <= DOORS; i += 1) { /* what carries the eaves */
        const float x = lerpf(west + 0.1f, east - 0.1f, (float)i / DOORS);
        add_box(set, (Vec3){ x - 0.06f, south - 0.42f, FLOOR_UP_M },
                (Vec3){ x + 0.06f, south - 0.30f, EAVE_UP_M - 0.05f }, THING_POST);
    }
}

/* Hollow like a cloth that hangs, and lifted at both ends. */
static void add_roof(LookSet *set, float eave_y, float ridge_y) {
    Vec3 points[ROOF_COLS * ROOF_ROWS], edge[ROOF_COLS * 2], ridge[ROOF_COLS * 3];
    const float west = LANE_HOUSE_WEST_M - 0.75f, east = LANE_HOUSE_EAST_M + 0.75f;
    const bool is_front = eave_y < ridge_y;
    for (int32_t col = 0; col < ROOF_COLS; col++) {
        const float u = (float)col / (ROOF_COLS - 1);
        const float x = is_front ? lerpf(west, east, u) : lerpf(east, west, u);
        const float lift = 0.16f * powf(fabsf(2 * u - 1), 5);
        for (int32_t row = 0; row < ROOF_ROWS; row++) {
            const float v = (float)row / (ROOF_ROWS - 1);
            const float z =
                lerpf(RIDGE_UP_M, EAVE_UP_M, v) - 0.55f * v * (1 - v) + lift * (0.4f + v);
            points[col + row * ROOF_COLS] = (Vec3){ x, lerpf(ridge_y, eave_y, v), z };
        }
        const Vec3 low = points[col + (ROOF_ROWS - 1) * ROOF_COLS], high = points[col];
        edge[col] = (Vec3){ low.x, low.y - 0.01f, low.z + 0.05f };
        edge[col + ROOF_COLS] = (Vec3){ low.x, low.y - 0.01f, low.z - 0.10f };
        ridge[col] = (Vec3){ x, ridge_y + 0.10f, high.z + 0.24f };
        ridge[col + ROOF_COLS] = (Vec3){ x, ridge_y - 0.10f, high.z + 0.24f };
        ridge[col + 2 * ROOF_COLS] = (Vec3){ x, ridge_y - 0.16f, high.z - 0.04f };
    }
    const uint32_t seed = MESH_KEPT + (uint32_t)set->mesh.letter_count;
    const MeshNet tiles = { points, ROOF_COLS, ROOF_ROWS, false, THING_TILE, seed };
    const MeshNet rim = { edge, ROOF_COLS, 2, false, THING_RIDGE, seed + 1 };
    const MeshNet top = { ridge, ROOF_COLS, 3, false, THING_RIDGE, seed + 2 };
    mesh_add_net(&set->mesh, &tiles);
    if (is_front) {
        mesh_add_letters(&set->mesh, &tiles, CELL);
        mesh_add_net(&set->mesh, &rim);
        mesh_add_letters(&set->mesh, &rim, (Vec2){ 0.09f, 0.14f });
        mesh_add_net(&set->mesh, &top);
        mesh_add_letters(&set->mesh, &top, (Vec2){ 0.085f, 0.13f });
    }
}

/* paper with light behind it, and light that falls out of it on the ground */
static void add_doors(LookSet *set) {
    const float south = LANE_HOUSE_SOUTH_M, wide = (LANE_HOUSE_EAST_M - LANE_HOUSE_WEST_M) / DOORS;
    for (int32_t i = 0; i < DOORS; i++) {
        const float x = LANE_HOUSE_WEST_M + wide * (float)i;
        const bool is_lit = i != 1;
        const Vec3 door[4] = { { x + 0.10f, south, WALL_UP_M - 0.25f },
                               { x + wide - 0.10f, south, WALL_UP_M - 0.25f },
                               { x + 0.10f, south, FLOOR_UP_M + 0.05f },
                               { x + wide - 0.10f, south, FLOOR_UP_M + 0.05f } };
        add_sheet(set, door, is_lit ? THING_PAPER : THING_PLANK, (Vec2){ 0.070f, 0.105f });
        const Vec3 frame[4] = { { x, south + 0.01f, WALL_UP_M },
                                { x + wide, south + 0.01f, WALL_UP_M },
                                { x, south + 0.01f, FLOOR_UP_M },
                                { x + wide, south + 0.01f, FLOOR_UP_M } };
        const MeshNet wall = { frame, 2, 2, false, THING_PLANK, MESH_KEPT };
        mesh_add_net(&set->mesh, &wall);
        if (is_lit) {
            add_lamp(set, (Vec3){ x + 0.5f * wide, south - 0.75f, 1.0f }, 0.42f);
        }
    }
}

/* profile: half its breadth and the height over the foot, from above to below */
static void add_turned(LookSet *set, Vec3 foot, const Vec2 *profile, int32_t rows, int32_t cols,
                       uint8_t stuff) {
    MeshRing rings[MESH_RINGS_MAX];
    Vec3 points[MESH_RINGS_MAX * ROUND];
    for (int32_t i = 0; i < rows; i++) {
        const Vec3 middle = { foot.x, foot.y, foot.z + profile[i].y };
        rings[i] = (MeshRing){ middle, { profile[i].x, 0, 0 }, { 0, profile[i].x, 0 } };
    }
    mesh_net_round(rings, rows, cols, points);
    const MeshNet net = { points, cols,  rows,
                          true,   stuff, MESH_KEPT + (uint32_t)set->mesh.letter_count };
    mesh_add_net(&set->mesh, &net);
    mesh_add_letters(&set->mesh, &net, FINE);
}

static void add_stone_lantern(LookSet *set) {
    static const Vec2 CAP[] = { { 0.02f, 1.64f }, { 0.06f, 1.57f }, { 0.03f, 1.50f },
                                { 0.10f, 1.44f }, { 0.20f, 1.34f }, { 0.31f, 1.26f },
                                { 0.31f, 1.21f }, { 0.15f, 1.20f } };
    static const Vec2 BOX[] = { { 0.19f, 1.20f }, { 0.19f, 1.02f }, { 0.19f, 0.84f } };
    static const Vec2 SHAFT[] = { { 0.19f, 0.84f }, { 0.27f, 0.81f }, { 0.25f, 0.72f },
                                  { 0.11f, 0.64f }, { 0.10f, 0.22f }, { 0.20f, 0.16f },
                                  { 0.30f, 0.12f }, { 0.32f, 0.0f } };
    add_turned(set, LANE_LANTERN_M, CAP, 8, 6, THING_STONE);
    add_turned(set, LANE_LANTERN_M, BOX, 3, 6, THING_FIRE);
    add_turned(set, LANE_LANTERN_M, SHAFT, 8, 6, THING_STONE);
    add_lamp(set, vec3_add(LANE_LANTERN_M, (Vec3){ -0.15f, -0.25f, 0.95f }), 0.95f);
}

static void add_paper_lantern(LookSet *set, Vec3 at) {
    static const Vec2 PAPER[] = { { 0.09f, 0.30f }, { 0.17f, 0.24f },   { 0.215f, 0.12f },
                                  { 0.22f, 0.0f },  { 0.215f, -0.12f }, { 0.17f, -0.24f },
                                  { 0.09f, -0.30f } };
    static const Vec2 LID[] = { { 0.01f, 0.36f }, { 0.10f, 0.35f }, { 0.10f, 0.29f } };
    add_turned(set, at, PAPER, 7, 12, THING_LAMP);
    add_turned(set, at, LID, 3, 8, THING_POST);
    add_lamp(set, vec3_add(at, (Vec3){ 0, -0.35f, -0.3f }), 0.55f);
}

/* Its letters stand in the rows of the picture, each where the eye meets the stone. */
static void add_rock(LookSet *set, Vec3 at, Vec3 half_m, uint32_t seed) {
    enum { RINGS = 8 };
    Vec3 points[RINGS * ROUND];
    for (int32_t row = 0; row < RINGS; row++) {
        const float down = 0.75f * PI_F * (float)row / (RINGS - 1);
        for (int32_t col = 0; col < ROUND; col++) {
            const float turn = TAU_F * (float)col / ROUND, wide = fmaxf(sinf(down), 0.02f);
            points[col + row * ROUND] =
                (Vec3){ at.x + half_m.x * wide * cosf(turn), at.y + half_m.y * wide * sinf(turn),
                        at.z + half_m.z * cosf(down) };
        }
    }
    const MeshNet net = { points, ROUND, RINGS, true, THING_STONE, MESH_KEPT + 50 + seed };
    mesh_add_net(&set->mesh, &net);
    const Vec3 right = picture_right(), up = vec3_cross(to_eye(), right);
    for (int32_t iy = -8; iy <= 8; iy++) {
        for (int32_t ix = -12; ix <= 12; ix++) {
            const Vec3 aside = vec3_add(vec3_scale(right, (float)ix * ROCK_CELL.x),
                                        vec3_scale(up, (float)iy * ROCK_CELL.y));
            Vec3 on;
            if (!meets_ball(aside, half_m, &on) || set->mesh.letter_count == set->mesh.letter_max) {
                continue;
            }
            set->mesh.letters[set->mesh.letter_count++] =
                (MeshLetter){ .pos = vec3_add(at, vec3_add(on, vec3_scale(to_eye(), 0.02f))),
                              .normal = vec3_norm(over(over(on, half_m), half_m)),
                              .grain = vec3_scale(up, -1),
                              .half_m = vec2_scale(ROCK_CELL, 0.5f),
                              .place = { 0.5f, 0.5f },
                              .seed = hash2_u32(ix, iy, seed),
                              .stuff = THING_ROCK };
        }
    }
}

/* the camera never turns, and leans little */
static Vec3 to_eye(void) {
    return (Vec3){ -cosf(LOOK_YAW_RAD) * cosf(LOOK_DOWN_RAD),
                   -sinf(LOOK_YAW_RAD) * cosf(LOOK_DOWN_RAD), sinf(LOOK_DOWN_RAD) };
}

static Vec3 picture_right(void) {
    return (Vec3){ sinf(LOOK_YAW_RAD), -cosf(LOOK_YAW_RAD), 0 };
}

/* where the eye that looks along `aside` meets a ball squeezed to half_m round 0 */
static bool meets_ball(Vec3 aside, Vec3 half_m, Vec3 *out_at) {
    const Vec3 q = over(to_eye(), half_m), p = over(aside, half_m); /* a ball of radius 1 */
    const float a = vec3_dot(q, q), b = vec3_dot(p, q), c = vec3_dot(p, p) - 1;
    const float root = b * b - a * c;
    if (root <= 0) {
        return false;
    }
    *out_at = vec3_add(aside, vec3_scale(to_eye(), (sqrtf(root) - b) / a));
    return true;
}

static Vec3 over(Vec3 v, Vec3 by) {
    return (Vec3){ v.x / by.x, v.y / by.y, v.z / by.z };
}

/* low and flat, its letters in rows for the eye above it */
static void add_flag(LookSet *set, Vec4 stone, uint32_t seed) {
    const float up = 0.06f, turned = 6 * hash_unit(1, 1, seed);
    Vec3 points[3 * ROUND];
    float reach[ROUND];
    for (int32_t col = 0; col < ROUND; col++) {
        const float turn = TAU_F * (float)col / ROUND;
        reach[col] = 1 + 0.10f * sinf(2 * turn + turned) + 0.07f * sinf(3 * turn + 2 * turned);
        const Vec2 rim = { stone.z * reach[col] * cosf(turn), stone.w * reach[col] * sinf(turn) };
        points[col] = (Vec3){ stone.x + 0.01f * rim.x, stone.y + 0.01f * rim.y, up };
        points[col + ROUND] = (Vec3){ stone.x + rim.x, stone.y + rim.y, up };
        points[col + 2 * ROUND] = (Vec3){ stone.x + 1.04f * rim.x, stone.y + 1.04f * rim.y, 0 };
    }
    const MeshNet net = { points, ROUND, 3, true, THING_FLAG, MESH_KEPT + seed };
    mesh_add_net(&set->mesh, &net);
    const Vec2 ahead = { cosf(LOOK_YAW_RAD), sinf(LOOK_YAW_RAD) }, right = { ahead.y, -ahead.x };
    const float wide = 0.070f, deep = 0.140f;
    for (int32_t iy = -6; iy <= 6; iy++) {
        for (int32_t ix = -10; ix <= 10; ix++) {
            const Vec2 at =
                vec2_add(vec2_scale(right, (float)ix * wide), vec2_scale(ahead, (float)iy * deep));
            const Vec2 share = { at.x / stone.z, at.y / stone.w };
            const float turn = atan2f(share.y, share.x);
            const int32_t col = (int32_t)((turn < 0 ? turn + TAU_F : turn) / TAU_F * ROUND) % ROUND;
            if (vec2_len(share) > 0.9f * reach[col] ||
                set->mesh.letter_count == set->mesh.letter_max) {
                continue;
            }
            set->mesh.letters[set->mesh.letter_count++] =
                (MeshLetter){ .pos = { stone.x + at.x, stone.y + at.y, up },
                              .normal = { 0, 0, 1 },
                              .grain = { -ahead.x, -ahead.y, 0 },
                              .half_m = { wide / 2, deep / 2 },
                              .place = { 0.5f + 0.5f * share.x, 0.5f - 0.5f * share.y },
                              .seed = hash2_u32(ix, iy, seed),
                              .stuff = THING_FLAG };
        }
    }
}

/* A trunk that leans and turns back, and clouds of needles on its boughs. The clouds are listed
 * from the farthest to the one nearest to the eye, for that is the order in which their letters
 * cover each other. */
static void add_pine(LookSet *set) {
    enum { ROWS = 7, BOUGH = 3 };
    static const Vec3 TRUNK[ROWS] = { { 0.45f, 0.15f, 3.45f },  { 0.10f, 0.10f, 2.75f },
                                      { -0.45f, 0.05f, 2.05f }, { -0.50f, 0.0f, 1.45f },
                                      { -0.10f, 0.0f, 0.80f },  { 0.05f, 0.0f, 0.35f },
                                      { 0, 0, -0.05f } };
    static const float THICK_M[ROWS] = { 0.04f, 0.075f, 0.10f, 0.12f, 0.14f, 0.17f, 0.25f };
    static const float BOUGH_M[BOUGH] = { 0.02f, 0.035f, 0.05f };
    static const struct {
        Vec3 at;
        Vec2 half_m;
        int32_t from; /* the place on the trunk where its bough begins */
    } PADS[CLOUDS] = {
        { { 1.35f, 0.25f, 1.95f }, { 0.60f, 0.18f }, 2 },
        { { -1.55f, 0.65f, 1.95f }, { 0.65f, 0.20f }, 3 },
        { { 0.75f, 0.85f, 2.55f }, { 0.75f, 0.22f }, 1 },
        { { -1.15f, -0.95f, 1.75f }, { 0.65f, 0.20f }, 3 },
        { { -0.35f, 0.40f, 3.15f }, { 0.70f, 0.24f }, 1 },
        { { -1.25f, -0.10f, 2.45f }, { 0.85f, 0.26f }, 2 },
        { { 0.55f, -0.65f, 2.40f }, { 0.70f, 0.22f }, 2 },
        { { 1.15f, -0.15f, 2.95f }, { 0.75f, 0.24f }, 1 },
        { { 0.50f, 0.15f, 3.60f }, { 0.75f, 0.30f }, 0 },
    };
    Vec3 along[ROWS];
    for (int32_t i = 0; i < ROWS; i++) {
        along[i] = vec3_add(LANE_PINE_M, TRUNK[i]);
    }
    add_wood(set, along, THICK_M, ROWS, 700);
    for (int32_t i = 0; i < CLOUDS; i++) {
        const Vec3 pad = vec3_add(LANE_PINE_M, PADS[i].at), root = along[PADS[i].from];
        const Vec3 half_way =
            vec3_add(vec3_scale(vec3_add(pad, root), 0.5f), (Vec3){ 0, 0, -0.1f });
        add_wood(set, (Vec3[BOUGH]){ pad, half_way, root }, BOUGH_M, BOUGH, 720 + (uint32_t)i);
        add_cushion(set, pad, PADS[i].half_m, 710 + (uint32_t)i);
    }
    for (int32_t i = 0; i < CLOUDS; i++) {
        add_cloud(set, vec3_add(LANE_PINE_M, PADS[i].at), PADS[i].half_m, 710 + (uint32_t)i);
    }
}

/* along: from its thin end to its thick one */
static void add_wood(LookSet *set, const Vec3 *along, const float *thick_m, int32_t rows,
                     uint32_t seed) {
    enum { COLS = 10 };
    MeshRing rings[MESH_RINGS_MAX];
    Vec3 points[MESH_RINGS_MAX * COLS];
    for (int32_t i = 0; i < rows; i++) {
        const Vec3 way =
            vec3_norm(vec3_sub(along[i > 0 ? i - 1 : 0], along[i + 1 < rows ? i + 1 : i]));
        const Vec3 east = vec3_norm(vec3_cross((Vec3){ 0, 1, 0 }, way));
        rings[i] = (MeshRing){ along[i], vec3_scale(east, thick_m[i]),
                               vec3_scale(vec3_cross(way, east), thick_m[i]) };
    }
    mesh_net_round(rings, rows, COLS, points);
    const MeshNet net = { points, COLS, rows, true, THING_BARK, MESH_KEPT + seed };
    mesh_add_net(&set->mesh, &net);
    add_bark(set, along, thick_m, rows, seed);
}

/* Bark in rows across the wood, as the eye sees it: letters of one size that stand upright, and not
 * a net that is squeezed where the wood turns away. */
static void add_bark(LookSet *set, const Vec3 *along, const float *thick_m, int32_t rows,
                     uint32_t seed) {
    static const char LEFT[] = "({({", MIDDLE[] = "|/|)|(!\\", RIGHT[] = ")})}", FLAT[] = "-=~-";
    const float wide_m = 0.40f * SIGN_TALL_M, step_m = 0.92f * SIGN_TALL_M;
    const Vec3 eye = to_eye(), right = picture_right(), up = vec3_cross(eye, right);
    float due_m = 0.5f * step_m; /* until the next row, as the eye measures it */
    int32_t row = 0;
    for (int32_t i = 0; i + 1 < rows; i++) {
        const Vec3 way = vec3_sub(along[i + 1], along[i]);
        const Vec2 seen = { vec3_dot(way, right), vec3_dot(way, up) };
        const float long_m = vec2_len(seen);
        const Vec3 across = vec3_norm(vec3_cross(eye, way));
        const float lean = atan2f(-seen.x, -seen.y); /* clockwise */
        const bool is_flat = fabsf(lean) > 0.9f;
        const float turn = is_flat ? 0 : clampf(lean, -SIGN_TURN_RAD, SIGN_TURN_RAD);
        for (; due_m < long_m; due_m += step_m, row++) {
            const float share = due_m / long_m, thick = lerpf(thick_m[i], thick_m[i + 1], share);
            /* a bough comes out of the dark only near the trunk, and not in even rows */
            const float gone = clampf((0.055f - thick) / 0.03f, 0, 1);
            if (is_flat && hash_unit(row, 7, seed) < gone) {
                continue;
            }
            const Vec3 middle = vec3_add(along[i], vec3_scale(way, share));
            const int32_t signs = 1 + (int32_t)(2 * thick / wide_m);
            for (int32_t k = 0; k < signs; k++) {
                const float off = ((float)k + 0.5f - 0.5f * (float)signs) * wide_m;
                const float out = sqrtf(fmaxf(thick * thick - off * off, 0));
                const uint32_t own = hash2_u32(row, k, seed);
                const Vec3 normal =
                    vec3_norm(vec3_add(vec3_scale(across, off), vec3_scale(eye, out)));
                const bool is_edge = signs > 2 && (k == 0 || k == signs - 1);
                const char letter = is_flat   ? FLAT[own & 3]
                                    : is_edge ? (k == 0 ? LEFT : RIGHT)[own & 3]
                                              : MIDDLE[own & 7];
                const MeshLetter sign = {
                    .pos = vec3_add(middle, vec3_scale(normal, thick + 0.02f)),
                    .normal = normal,
                    .place = { 0, is_flat ? 0.45f * (1 - gone) + 0.05f : 1 },
                    .seed = own,
                    .stuff = THING_BARK,
                };
                add_sign(set, &sign, letter, turn);
            }
        }
        due_m -= long_m;
    }
}

/* the dark inside of a cloud, which also throws its shadow */
static void add_cushion(LookSet *set, Vec3 middle, Vec2 half_m, uint32_t seed) {
    static const Vec2 CUSHION[] = {
        { 0.02f, 0.7f }, { 0.38f, 0.5f }, { 0.56f, 0.1f }, { 0.36f, -0.1f }, { 0.02f, -0.2f }
    };
    const Vec3 right = picture_right(), ahead = { -right.y, right.x, 0 };
    MeshRing rings[5];
    Vec3 points[5 * ROUND];
    for (int32_t i = 0; i < 5; i++) {
        const float wide = half_m.x * CUSHION[i].x;
        rings[i] = (MeshRing){ { middle.x, middle.y, middle.z + half_m.y * CUSHION[i].y },
                               vec3_scale(right, wide),
                               vec3_scale(ahead, CLOUD_DEEP * wide) };
    }
    mesh_net_round(rings, 5, ROUND, points);
    const MeshNet net = { points, ROUND, 5, true, THING_NEEDLE, MESH_KEPT + seed };
    mesh_add_net(&set->mesh, &net);
}

/* Sprays of needles all over its upper side, in rows from the far side to the near one. It is a
 * flat shelf, and at its edge the sprays stand single. */
static void add_cloud(LookSet *set, Vec3 middle, Vec2 half_m, uint32_t seed) {
    const Vec3 right = picture_right(), ahead = { -right.y, right.x, 0 };
    const Vec2 cell = { 1.80f * SIGN_TALL_M, 1.60f * SIGN_TALL_M };
    const float wide = half_m.x, deep = CLOUD_DEEP * half_m.x;
    for (int32_t iy = 8; iy >= -8; iy--) {
        for (int32_t ix = -10; ix <= 10; ix++) {
            const float loose_x = hash_unit(ix, iy, seed + 40) - 0.5f;
            const float loose_y = hash_unit(ix, iy, seed + 41) - 0.5f;
            const Vec2 at = { ((float)ix + 0.5f * (float)(iy & 1) + 0.5f * loose_x) * cell.x / wide,
                              ((float)iy + 0.5f * loose_y) * cell.y / deep };
            const float out = vec2_len(at);
            if (out > 0.62f + 0.55f * hash_unit(ix, iy, seed + 42)) {
                continue;
            }
            const float up = sqrtf(fmaxf(1 - out * out, 0));
            const Vec3 on =
                vec3_add(vec3_add(vec3_scale(right, at.x * wide), vec3_scale(ahead, at.y * deep)),
                         (Vec3){ 0, 0, up * half_m.y });
            const Vec3 normal = vec3_norm(
                vec3_add(vec3_add(vec3_scale(right, at.x / wide), vec3_scale(ahead, at.y / deep)),
                         (Vec3){ 0, 0, (up + 0.2f) / half_m.y }));
            /* bright behind and dark in front: so one shelf stands out before the next */
            const float light = lerpf(0.28f, 1.7f, clampf(0.5f + 0.6f * at.y, 0, 1));
            add_spray(set, vec3_add(middle, on), normal, 0.75f * at.x, light,
                      hash2_u32(ix, iy, seed));
        }
    }
}

/* The needles at the end of a twig: letters that point away from its bud, most of them upwards. The
 * way each points decides which letter it is. leaning: the whole spray, clockwise. */
static void add_spray(LookSet *set, Vec3 middle, Vec3 normal, float leaning, float light,
                      uint32_t seed) {
    static const struct {
        float turn_deg, out; /* from upright, clockwise; from the bud, in heights of a letter */
        float light, share;  /* how bright, and how often it is there */
    } NEEDLES[] = { { 180, 0.85f, 0.45f, 0.4f }, { -148, 0.88f, 0.50f, 0.5f },
                    { 148, 0.88f, 0.50f, 0.5f }, { -92, 1.02f, 0.65f, 0.6f },
                    { 92, 1.02f, 0.65f, 0.6f },  { -88, 0.55f, 0.75f, 0.9f },
                    { 88, 0.55f, 0.75f, 0.9f },  { -58, 1.04f, 0.95f, 0.9f },
                    { 58, 1.04f, 0.95f, 0.9f },  { -28, 0.97f, 1.05f, 1 },
                    { 28, 0.97f, 1.05f, 1 },     { 0, 0.98f, 1.20f, 1 } };
    static const char UP[] = "||!Y", RIGHT[] = "///v", LEFT[] = "\\\\\\v", ASIDE[] = "--=~";
    const Vec3 right = picture_right(), up = vec3_cross(to_eye(), right);
    MeshLetter sign = {
        .pos = vec3_add(middle, vec3_scale(to_eye(), 0.06f)),
        .normal = normal,
        .place = { 0, 0.85f * light },
        .seed = seed,
        .stuff = THING_NEEDLE,
    };
    MeshLetter inside = sign; /* a space: things.glsl makes it the dark between the needles */
    inside.pos = vec3_sub(middle, vec3_scale(to_eye(), SPRAY_INSIDE_M));
    add_sign(set, &inside, ' ', 0);
    const Vec3 bud = sign.pos;
    add_sign(set, &sign, (seed & 768) == 0 ? 'x' : '*', 0);
    for (int32_t i = 0; i < (int32_t)(sizeof NEEDLES / sizeof NEEDLES[0]); i++) {
        if (hash_unit(i, 1, seed) > NEEDLES[i].share) {
            continue;
        }
        const float turn =
            NEEDLES[i].turn_deg * PI_F / 180 + leaning + 0.2f * (hash_unit(i, 3, seed) - 0.5f);
        const float lean = remainderf(turn, PI_F); /* a line has no head: -90 .. 90 degrees */
        const uint32_t any = hash2_u32(i, 2, seed) & 3;
        const bool is_up = fabsf(lean) < 0.24f, is_aside = fabsf(lean) > 1.15f;
        const char letter = is_up      ? UP[any]
                            : is_aside ? ASIDE[any]
                            : lean > 0 ? RIGHT[any]
                                       : LEFT[any];
        const float straight = is_up      ? 0
                               : is_aside ? copysignf(0.5f * PI_F, lean)
                                          : copysignf(SLANT_RAD, lean);
        const float out_m = NEEDLES[i].out * SIGN_TALL_M;
        sign.pos = vec3_add(bud, vec3_add(vec3_scale(right, sinf(turn) * out_m),
                                          vec3_scale(up, cosf(turn) * out_m)));
        sign.place.y = light * NEEDLES[i].light;
        add_sign(set, &sign, letter, clampf(lean - straight, -SIGN_TURN_RAD, SIGN_TURN_RAD));
    }
}

/* a letter that stands in the picture's plane; place.x tells things.glsl which one */
static void add_sign(LookSet *set, const MeshLetter *sign, char letter, float turn_rad) {
    if (set->mesh.letter_count == set->mesh.letter_max) {
        return;
    }
    const Vec3 right = picture_right(), up = vec3_cross(to_eye(), right);
    MeshLetter *out = &set->mesh.letters[set->mesh.letter_count++];
    *out = *sign;
    out->grain = vec3_add(vec3_scale(up, -cosf(turn_rad)), vec3_scale(right, -sinf(turn_rad)));
    out->half_m = (Vec2){ 0.25f * SIGN_TALL_M, 0.5f * SIGN_TALL_M };
    if (letter == ' ') {
        out->half_m = (Vec2){ SPRAY_INSIDE_M, SPRAY_INSIDE_M };
    }
    out->place.x = (float)(letter - ' ');
}
