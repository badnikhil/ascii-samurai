#include "lane_set.h"

#include <math.h>

#include "hash.h"
#include "look_lamps.h"

#define ROUND 16
#define EAVE_UP_M 2.75f
#define RIDGE_UP_M 4.35f
#define EAVE_OUT_M 0.55f
#define FLOOR_UP_M 0.45f
#define WALL_UP_M 2.70f
#define ROOF_COLS 13
#define ROOF_ROWS 6
#define DOORS 5
#define LATTICE { 4, 5 } /* as in things.glsl */
#define NEEDLES_PER_CLOUD 520
#define CLOUDS 9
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
static void add_cloud(LookSet *set, Vec3 middle, Vec2 half_m, uint32_t seed);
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
        const LampMark paper = look_lamps_mark(set);
        add_sheet(set, door, is_lit ? THING_PAPER : THING_PLANK, (Vec2){ 0.070f, 0.105f });
        const Vec3 frame[4] = { { x, south + 0.01f, WALL_UP_M },
                                { x + wide, south + 0.01f, WALL_UP_M },
                                { x, south + 0.01f, FLOOR_UP_M },
                                { x + wide, south + 0.01f, FLOOR_UP_M } };
        const MeshNet wall = { frame, 2, 2, false, THING_PLANK, MESH_KEPT };
        mesh_add_net(&set->mesh, &wall);
        if (is_lit) {
            add_lamp(set, (Vec3){ x + 0.5f * wide, south - 0.75f, 1.0f }, 0.42f);
            look_lamps_behind(set, &(LampDoor){ door[0], door[1], door[2], LATTICE });
            look_lamps_own(set, paper, 0);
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
    const LampMark mark = look_lamps_mark(set);
    add_turned(set, LANE_LANTERN_M, CAP, 8, 6, THING_STONE);
    add_turned(set, LANE_LANTERN_M, BOX, 3, 6, THING_FIRE);
    add_turned(set, LANE_LANTERN_M, SHAFT, 8, 6, THING_STONE);
    add_lamp(set, vec3_add(LANE_LANTERN_M, (Vec3){ 0, 0, 1.02f }), 0.95f);
    look_lamps_is_flame(set);
    look_lamps_own(set, mark, 0);
}

static void add_paper_lantern(LookSet *set, Vec3 at) {
    static const Vec2 PAPER[] = { { 0.09f, 0.30f }, { 0.17f, 0.24f },   { 0.215f, 0.12f },
                                  { 0.22f, 0.0f },  { 0.215f, -0.12f }, { 0.17f, -0.24f },
                                  { 0.09f, -0.30f } };
    static const Vec2 LID[] = { { 0.01f, 0.36f }, { 0.10f, 0.35f }, { 0.10f, 0.29f } };
    const LampMark mark = look_lamps_mark(set);
    add_turned(set, at, PAPER, 7, 12, THING_LAMP);
    add_turned(set, at, LID, 3, 8, THING_POST);
    add_lamp(set, at, 0.55f);
    look_lamps_hangs(set, 0.65f);
    look_lamps_own(set, mark, 0);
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
    const Vec3 to_eye = { -cosf(LOOK_YAW_RAD) * cosf(LOOK_DOWN_RAD),
                          -sinf(LOOK_YAW_RAD) * cosf(LOOK_DOWN_RAD), sinf(LOOK_DOWN_RAD) };
    const Vec3 right = { sinf(LOOK_YAW_RAD), -cosf(LOOK_YAW_RAD), 0 };
    const Vec3 up = vec3_cross(to_eye, right);
    const Vec3 q = over(to_eye, half_m); /* from here on the stone is a ball of radius 1 */
    for (int32_t iy = -8; iy <= 8; iy++) {
        for (int32_t ix = -12; ix <= 12; ix++) {
            const Vec3 aside = vec3_add(vec3_scale(right, (float)ix * ROCK_CELL.x),
                                        vec3_scale(up, (float)iy * ROCK_CELL.y));
            const Vec3 p = over(aside, half_m);
            const float a = vec3_dot(q, q), b = vec3_dot(p, q), c = vec3_dot(p, p) - 1;
            const float root = b * b - a * c;
            if (root <= 0 || set->mesh.letter_count == set->mesh.letter_max) {
                continue;
            }
            const float far_m = (sqrtf(root) - b) / a;
            const Vec3 on = vec3_add(aside, vec3_scale(to_eye, far_m));
            set->mesh.letters[set->mesh.letter_count++] =
                (MeshLetter){ .pos = vec3_add(at, vec3_add(on, vec3_scale(to_eye, 0.02f))),
                              .normal = vec3_norm(over(over(on, half_m), half_m)),
                              .grain = vec3_scale(up, -1),
                              .half_m = vec2_scale(ROCK_CELL, 0.5f),
                              .place = { 0.5f, 0.5f },
                              .seed = hash2_u32(ix, iy, seed),
                              .stuff = THING_ROCK };
        }
    }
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

/* a trunk that leans and turns back, and clouds of needles on its boughs */
static void add_pine(LookSet *set) {
    static const Vec3 TRUNK[] = { { 0.45f, 0.15f, 3.45f },  { 0.10f, 0.10f, 2.75f },
                                  { -0.45f, 0.05f, 2.05f }, { -0.50f, 0.0f, 1.45f },
                                  { -0.10f, 0.0f, 0.80f },  { 0.05f, 0.0f, 0.35f },
                                  { 0, 0, -0.05f } };
    static const float THICK_M[] = { 0.04f, 0.075f, 0.10f, 0.12f, 0.14f, 0.17f, 0.25f };
    static const struct {
        Vec3 at;
        Vec2 half_m;
    } PADS[CLOUDS] = { { { 0.50f, 0.15f, 3.60f }, { 0.75f, 0.30f } },
                       { { -0.35f, 0.40f, 3.15f }, { 0.70f, 0.24f } },
                       { { 1.15f, -0.15f, 2.95f }, { 0.75f, 0.24f } },
                       { { -1.25f, -0.10f, 2.45f }, { 0.85f, 0.26f } },
                       { { 0.55f, -0.65f, 2.40f }, { 0.70f, 0.22f } },
                       { { 0.75f, 0.85f, 2.55f }, { 0.75f, 0.22f } },
                       { { -1.55f, 0.65f, 1.95f }, { 0.65f, 0.20f } },
                       { { -1.15f, -0.95f, 1.75f }, { 0.65f, 0.20f } },
                       { { 1.35f, 0.25f, 1.95f }, { 0.60f, 0.18f } } };
    MeshRing rings[7];
    Vec3 points[7 * ROUND];
    for (int32_t i = 0; i < 7; i++) {
        rings[i] = (MeshRing){ vec3_add(LANE_PINE_M, TRUNK[i]),
                               { THICK_M[i], 0, 0 },
                               { 0, THICK_M[i], 0 } };
    }
    mesh_net_round(rings, 7, 10, points);
    const MeshNet net = { points, 10, 7, true, THING_BARK, MESH_KEPT + 700 };
    mesh_add_net(&set->mesh, &net);
    mesh_add_letters(&set->mesh, &net, (Vec2){ 0.05f, 0.09f });
    for (int32_t i = 0; i < CLOUDS; i++) {
        add_cloud(set, vec3_add(LANE_PINE_M, PADS[i].at), PADS[i].half_m, 710 + (uint32_t)i);
    }
}

/* a dark cushion, and needles that stand out of it */
static void add_cloud(LookSet *set, Vec3 middle, Vec2 half_m, uint32_t seed) {
    static const Vec2 CUSHION[] = {
        { 0.02f, 0.8f }, { 0.45f, 0.6f }, { 0.72f, 0.1f }, { 0.4f, -0.3f }, { 0.02f, -0.4f }
    };
    MeshRing rings[5];
    Vec3 points[5 * ROUND];
    for (int32_t i = 0; i < 5; i++) {
        const float wide = half_m.x * CUSHION[i].x;
        rings[i] = (MeshRing){ { middle.x, middle.y, middle.z + half_m.y * CUSHION[i].y },
                               { wide, 0, 0 },
                               { 0, wide, 0 } };
    }
    mesh_net_round(rings, 5, ROUND, points);
    const MeshNet net = { points, ROUND, 5, true, THING_NEEDLE, MESH_KEPT + seed };
    mesh_add_net(&set->mesh, &net);
    const int32_t count = (int32_t)(NEEDLES_PER_CLOUD * half_m.x * half_m.x / 0.5f);
    for (int32_t i = 0; i < count && set->mesh.letter_count < set->mesh.letter_max; i++) {
        const float turn = TAU_F * hash_unit(i, 0, seed), out = sqrtf(hash_unit(i, 1, seed));
        const float up = 0.9f * sqrtf(fmaxf(1 - out * out, 0));
        /* the rim is frayed into tufts */
        const float reach = half_m.x * out * (0.88f + 0.16f * sinf(7 * turn + (float)seed));
        const Vec3 away = vec3_norm(
            (Vec3){ cosf(turn) * (0.25f + out), sinf(turn) * (0.25f + out), 0.75f - 0.35f * out });
        const Vec3 loose = { hash_unit(i, 2, seed) - 0.5f, hash_unit(i, 3, seed) - 0.5f,
                             hash_unit(i, 4, seed) - 0.5f };
        const Vec3 along = vec3_norm(vec3_add(away, vec3_scale(loose, 0.9f)));
        set->mesh.letters[set->mesh.letter_count++] = (MeshLetter){
            .pos = { middle.x + reach * cosf(turn), middle.y + reach * sinf(turn),
                     middle.z + half_m.y * up },
            .normal = away,
            .grain = vec3_scale(along, -1),
            .half_m = { 0.008f, 0.075f + 0.03f * hash_unit(i, 5, seed) },
            .place = { hash_unit(i, 6, seed), out },
            .seed = hash2_u32(i, 7, seed),
            .stuff = THING_NEEDLE,
        };
    }
}
