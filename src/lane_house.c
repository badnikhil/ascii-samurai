#include "lane_house.h"

#include <math.h>

#include "hash.h"
#include "lane_set.h"
#include "look_lamps.h"
#include "set_build.h"

#define WEST LANE_HOUSE_WEST_M
#define EAST LANE_HOUSE_EAST_M
#define SOUTH LANE_HOUSE_SOUTH_M
#define NORTH LANE_HOUSE_NORTH_M
#define BAYS LANE_HOUSE_BAYS
#define BAY_M ((EAST - WEST) / BAYS)
#define FLOOR_M LANE_FLOOR_M
#define DOOR_TOP_M 2.25f
#define WALL_TOP_M 3.0f
#define POST_M LANE_POST_M

/* Higher than most and less deep: the camera looks down by 48 degrees, and the eaves must not hide
 * the doors. */
#define EAVE_M LANE_EAVE_M
#define EAVE_OUT_M 0.70f
#define GABLE_OUT_M 0.40f
#define RIDGE_M 4.75f
#define SAG_M 0.16f  /* a tiled roof hangs like a cloth */
#define LIFT_M 0.10f /* and rises at both ends */
#define ROOF_COLS 17
#define ROOF_ROWS 7
#define TILE_M 0.165f

/* she walks under them (1.65 m and her hair), and over them are the eaves */
#define LANTERN_HALF_M 0.27f
#define LANTERN_OUT_M 0.74f /* at the edge of the roof: farther in it would hide them */
#define LANTERN_M (FLOOR_M + 1.86f + LANTERN_HALF_M)

#define KOSHI_M 0.32f /* the board at the foot of a paper door */
#define PANES_ACROSS 2
#define PANES_DOWN 5
#define BAR_M 0.036f
#define FRAME_M 0.075f

#define OPEN_BAY 2 /* its right door stands open */
#define WALL_BAY 0
#define OPEN_WEST_M (WEST + OPEN_BAY * BAY_M + 0.42f)
#define ROOM_DEEP_M 2.6f

static const SetWeave BOARDS = { "==#=H=#=", SET_WOOD, { 0.068f, 0.085f }, 1.0f, 0.12f };
static const SetWeave BOARD_EDGE = { "====-", SET_WOOD, { 0.075f, 0.10f }, 1.25f, 0.15f };
static const SetWeave OLD_BOARDS = { "||l|!:|i", SET_BEAM, { 0.080f, 0.125f }, 0.75f, 0.35f };
static const SetWeave POSTS = { "|l|H|I", SET_BEAM, { 0.055f, 0.110f }, 1.5f, 0.15f };
static const SetWeave BEAMS = { "==-==~", SET_BEAM, { 0.070f, 0.110f }, 1.4f, 0.20f };
static const SetWeave PLASTER = { "::%:;:%.", SET_PLASTER, { 0.064f, 0.090f }, 1.7f, 0.12f };
static const SetWeave TILES = { "U", SET_TILE, { TILE_M, TILE_M }, 0.80f, 0.35f };
static const SetWeave TILE_ENDS = { "O@", SET_TILE, { 0.150f, 0.150f }, 1.5f, 0.15f };
static const SetWeave RIDGE_ROWS = { "=", SET_TILE, { 0.100f, 0.085f }, 1.3f, 0.15f };
static const SetWeave STONES = { "oO%8o0", SET_STONE, { 0.070f, 0.090f }, 0.9f, 0.25f };
static const SetWeave LOG_ENDS = { "O@O0", SET_WOOD, { 0.135f, 0.135f }, 1.0f, 0.40f };
static const SetWeave LOGS = { "=-==~", SET_BEAM, { 0.080f, 0.135f }, 1.1f, 0.30f };
static const SetWeave MATS = { "=#==#=", SET_TATAMI, { 0.065f, 0.080f }, 0.9f, 0.12f };
static const SetWeave MAT_EDGES = { "#", SET_INDIGO, { 0.050f, 0.050f }, 0.8f, 0.0f };

const Vec4 LANE_STEP_M = { OPEN_WEST_M + 0.05f, SOUTH - LANE_DECK_M - 0.56f, OPEN_WEST_M + 1.40f,
                           SOUTH - LANE_DECK_M - 0.04f };

static void add_frame(LookSet *set);
static void add_veranda(LookSet *set);
static void add_doors(LookSet *set);
static void add_shoji(LookSet *set, float west, float y);
static void add_paper_signs(LookSet *set, const SetFace *paper, Vec2 clear, int32_t seed);
static void add_shoji_bars(LookSet *set, const SetFace *bars, Vec2 size, float pane_m);
static float light_behind(Vec2 at_m);
static char dense_sign(float tone, uint32_t nth);
static void add_wall_bay(LookSet *set);
static void add_west_end(LookSet *set);
static void add_barred_window(LookSet *set, const SetFace *wall, Vec2 at_m, Vec2 size_m);
static void add_room(LookSet *set);
static void add_tea(LookSet *set, Vec3 on);
static void add_oil_lamp(LookSet *set, Vec3 foot);
static void add_roof(LookSet *set);
static void add_roof_sides(LookSet *set);
static void add_ridge_and_eaves(LookSet *set);
static void add_gable_boards(LookSet *set);
static Vec3 roof_at(float u, float v, bool is_front);
static void add_lantern(LookSet *set, Vec3 at);

void lane_house_build(LookSet *set) {
    add_frame(set);
    add_veranda(set);
    add_doors(set);
    add_wall_bay(set);
    add_west_end(set);
    add_room(set);
    add_roof(set);
    add_lantern(set, (Vec3){ WEST + 1.5f * BAY_M, SOUTH - LANTERN_OUT_M, LANTERN_M });
    add_lantern(set, (Vec3){ WEST + 4.0f * BAY_M, SOUTH - LANTERN_OUT_M, LANTERN_M });
}

/* posts on stones carry the eaves; a beam lies on the doors */
static void add_frame(LookSet *set) {
    const float before = LANE_POST_Y_M;
    for (int32_t i = 0; i <= BAYS; i++) {
        const float x = WEST + BAY_M * (float)i;
        set_box(set, (Vec3){ x - 0.5f * POST_M, SOUTH - 0.03f, FLOOR_M },
                (Vec3){ x + 0.5f * POST_M, SOUTH + 0.08f, WALL_TOP_M }, &POSTS, &POSTS);
        if (lane_house_has_post(i)) {
            const float at = lane_house_post_x(i);
            set_box(set, (Vec3){ at - 0.5f * POST_M, before - 0.5f * POST_M, 0.12f },
                    (Vec3){ at + 0.5f * POST_M, before + 0.5f * POST_M, EAVE_M }, &POSTS, &POSTS);
            set_box(set, (Vec3){ at - 0.17f, before - 0.17f, 0 },
                    (Vec3){ at + 0.17f, before + 0.15f, 0.13f }, &STONES, &STONES);
        }
    }
    set_box(set, (Vec3){ WEST, SOUTH - 0.05f, DOOR_TOP_M }, (Vec3){ EAST, SOUTH, 2.37f }, &BEAMS,
            &BEAMS);
    const SetFace over = set_face_south(WEST, SOUTH + 0.03f, WALL_TOP_M);
    set_cover(set, &over, (Vec2){ EAST - WEST, WALL_TOP_M - 2.37f }, &PLASTER);
}

/* boards along the house, black between them; before the open door a stone to step from, and on it
 * her sandals */
static void add_veranda(LookSet *set) {
    enum { BOARD_COUNT = 5 };
    const float front = SOUTH - LANE_DECK_M, wide = LANE_DECK_M / BOARD_COUNT;
    for (int32_t i = 0; i < BOARD_COUNT; i++) { /* long ones, each of its own shade */
        SetWeave board = BOARDS;
        board.tone *= 0.80f + 0.40f * hash_unit(i, 0, 5);
        const SetFace floor = set_face_up(WEST, SOUTH - wide * (float)i, FLOOR_M);
        set_body(set, &floor, (Vec2){ EAST - WEST, wide }, SET_WOOD);
        set_signs(set, &floor, (Vec2){ EAST - WEST, wide - 0.022f }, &board);
    }
    const SetFace edge = set_face_south(WEST, front, FLOOR_M);
    set_cover(set, &edge, (Vec2){ EAST - WEST, 0.11f }, &BOARD_EDGE);
    const SetFace under = set_face_south(WEST, front + 0.12f, FLOOR_M - 0.11f);
    set_body(set, &under, (Vec2){ EAST - WEST, FLOOR_M }, SET_BEAM);
    const SetFace end = set_face_west(WEST, SOUTH, FLOOR_M);
    set_cover(set, &end, (Vec2){ LANE_DECK_M, 0.11f }, &BOARD_EDGE);

    const float west = LANE_STEP_M.x, top = LANE_STEP_UP_M;
    static const SetWeave BARE = { "%&:8o;%", SET_STONE, { 0.075f, 0.105f }, 1.3f, 0.2f };
    static const SetWeave RIM = { "=", SET_STONE, { 0.075f, 0.085f }, 1.9f, 0.1f };
    set_box(set, (Vec3){ west, LANE_STEP_M.y, 0 }, (Vec3){ LANE_STEP_M.z, LANE_STEP_M.w, top },
            &BARE, &BARE);
    const SetFace lip = set_face_up(west, front - 0.475f, top + 0.01f);
    set_signs(set, &lip, (Vec2){ 1.35f, 0.085f }, &RIM); /* the edge one steps on */
    const SetFace slab = set_face_up(west, front - 0.04f, top + 0.02f);
    for (int32_t i = 0; i < 2; i++) {
        const float x = 0.42f + 0.17f * (float)i;
        set_sign(set, &slab, &(SetSign){ { x, 0.21f }, { 0.13f, 0.30f }, SET_STRAW, '0', 0.9f });
        set_sign(set, &slab, &(SetSign){ { x, 0.17f }, { 0.10f, 0.15f }, SET_RED, 'v', 2.0f });
    }
}

static void add_doors(LookSet *set) {
    LampMark mark = look_lamps_mark(set); /* the open door goes dark with its neighbour */
    for (int32_t bay = 0; bay < BAYS; bay++) {
        const float west = WEST + BAY_M * (float)bay;
        if (bay == WALL_BAY) {
            continue;
        }
        if (bay == OPEN_BAY) { /* one door pushed behind the next bay's, one half way */
            add_shoji(set, OPEN_WEST_M - 0.5f * BAY_M, SOUTH + 0.06f);
            continue;
        }
        add_shoji(set, west, SOUTH + 0.02f);
        add_shoji(set, west + 0.5f * BAY_M, SOUTH + 0.05f);
        set_lamp(set, (Vec3){ west + 0.5f * BAY_M, SOUTH - 0.65f, 0.95f }, 0.70f);
        const float left = west + FRAME_M, right = west + BAY_M - FRAME_M;
        const float top = DOOR_TOP_M - FRAME_M, low = FLOOR_M + KOSHI_M, y = SOUTH + 0.02f;
        look_lamps_behind(set, &(LampDoor){ { left, y, top },
                                            { right, y, top },
                                            { left, y, low },
                                            { 2 * PANES_ACROSS, PANES_DOWN } });
        look_lamps_own(set, mark, 0);
        mark = look_lamps_mark(set);
    }
}

/* A sliding door: paper on a lattice of thin bars, a board at its foot. The bars are gaps in the
 * light, each with a line of dim signs along it. */
static void add_shoji(LookSet *set, float west, float y) {
    const float wide = 0.5f * BAY_M, high = DOOR_TOP_M - FLOOR_M;
    const SetFace door = set_face_south(west, y, DOOR_TOP_M);
    const SetFace bars = set_face_south(west, y - 0.012f, DOOR_TOP_M);
    const Vec2 pane = { (wide - 2 * FRAME_M) / PANES_ACROSS,
                        (high - KOSHI_M - 2 * FRAME_M) / PANES_DOWN };
    const Vec2 clear = { pane.x - BAR_M, pane.y - BAR_M };
    set_body(set, &door, (Vec2){ wide, high }, SET_BEAM);
    for (int32_t row = 0; row < PANES_DOWN; row++) {
        for (int32_t col = 0; col < PANES_ACROSS; col++) {
            const Vec2 corner = { FRAME_M + pane.x * (float)col + 0.5f * BAR_M,
                                  FRAME_M + pane.y * (float)row + 0.5f * BAR_M };
            const SetFace paper =
                set_face_south(west + corner.x, y - 0.004f, DOOR_TOP_M - corner.y);
            set_body(set, &paper, clear, SET_SHOJI);
            add_paper_signs(set, &paper, clear, row * 5 + col * 3);
        }
    }
    add_shoji_bars(set, &bars, (Vec2){ wide, high }, pane.y);
    const SetFace board = set_face_south(west + FRAME_M, y - 0.012f, FLOOR_M + KOSHI_M);
    set_signs(set, &board, (Vec2){ wide - 2 * FRAME_M, KOSHI_M - FRAME_M }, &OLD_BOARDS);
}

/* the light on one pane, by what is behind it */
static void add_paper_signs(LookSet *set, const SetFace *paper, Vec2 clear, int32_t seed) {
    enum { ACROSS = 5, DOWN = 3 };
    const Vec2 cell = { clear.x / ACROSS, clear.y / DOWN };
    for (int32_t i = 0; i < ACROSS * DOWN; i++) {
        const Vec2 at = { ((float)(i % ACROSS) + 0.5f) * cell.x,
                          ((float)(i / ACROSS) + 0.5f) * cell.y };
        const float tone = light_behind((Vec2){ paper->at.x + at.x, paper->at.z - at.y });
        set_sign(
            set, paper,
            &(SetSign){ at, cell, SET_SHOJI, dense_sign(tone, (uint32_t)(i * 7 + seed)), tone });
    }
}

/* the lattice across, and the frame on both sides; pane_m: from bar to bar */
static void add_shoji_bars(LookSet *set, const SetFace *bars, Vec2 size, float pane_m) {
    for (int32_t row = 0; row <= PANES_DOWN; row++) {
        const float down = FRAME_M + pane_m * (float)row;
        for (int32_t i = 0; i < 12; i++) {
            set_sign(set, bars,
                     &(SetSign){ { size.x * ((float)i + 0.5f) / 12, down },
                                 { size.x / 12, 0.075f },
                                 SET_BEAM,
                                 '-',
                                 1.1f });
        }
    }
    for (int32_t i = 0; i < 14; i++) {
        const float down = size.y * ((float)i + 0.5f) / 14;
        for (int32_t side = 0; side < 2; side++) {
            const float x = side == 0 ? 0.5f * FRAME_M : size.x - 0.5f * FRAME_M;
            set_sign(set, bars,
                     &(SetSign){ { x, down }, { 0.075f, size.y / 14 }, SET_WOOD, 'H', 1.3f });
        }
    }
}

/* How bright the paper is at (x, up): lamps stand low in the rooms, and before them things of the
 * house whose shadows fall on it. */
static float light_behind(Vec2 at_m) {
    static const Vec4 LAMPS[] = { { -4.25f, 0.95f, 0.62f, 1.0f },
                                  { -0.95f, 0.90f, 0.70f, 1.1f },
                                  { 1.05f, 1.05f, 0.55f, 0.75f } }; /* x, up, how far, how much */
    static const Vec4 THINGS[] = { { -3.62f, 0.85f, 0.26f, 0.42f }, /* a chest: middle, half size */
                                   { -3.62f, 1.36f, 0.05f, 0.13f }, /* a vase on it */
                                   { -0.35f, 0.86f, 0.33f, 0.08f }, /* a low table */
                                   { -0.35f, 1.05f, 0.06f, 0.12f },
                                   { 0.72f, 1.55f, 0.10f, 0.42f } }; /* a scroll */
    float light = 0.42f;
    for (int32_t i = 0; i < 3; i++) {
        const float x = (at_m.x - LAMPS[i].x) / LAMPS[i].z, up = (at_m.y - LAMPS[i].y) / 0.75f;
        light += LAMPS[i].w * expf(-(x * x + up * up));
    }
    float shade = 0;
    for (int32_t i = 0; i < 5; i++) {
        const float x = fabsf(at_m.x - THINGS[i].x) - THINGS[i].z;
        const float up = fabsf(at_m.y - THINGS[i].y) - THINGS[i].w;
        shade = fmaxf(shade, 1 - clampf(fmaxf(x, up) / 0.05f, 0, 1));
    }
    return light * (1 - 0.62f * shade);
}

static char dense_sign(float tone, uint32_t nth) {
    return (tone < 0.55f ? "%H8N" : "#@&8")[nth & 3u];
}

/* the bay at the west: boards, plaster, a window with bars */
static void add_wall_bay(LookSet *set) {
    const SetFace wall = set_face_south(WEST, SOUTH + 0.02f, DOOR_TOP_M);
    const float boards = 0.85f, plaster = DOOR_TOP_M - FLOOR_M - boards;
    set_cover(set, &wall, (Vec2){ BAY_M, plaster }, &PLASTER);
    const SetFace low = set_face_south(WEST, SOUTH + 0.015f, FLOOR_M + boards);
    set_cover(set, &low, (Vec2){ BAY_M, boards }, &OLD_BOARDS);
    set_box(set, (Vec3){ WEST, SOUTH - 0.03f, FLOOR_M + boards - 0.05f },
            (Vec3){ WEST + BAY_M, SOUTH, FLOOR_M + boards + 0.05f }, &BEAMS, &BEAMS);
    add_barred_window(set, &wall, (Vec2){ 0.45f, 0.22f }, (Vec2){ 0.75f, 0.52f });
}

/* boards below, plaster above between the posts, up to the gable */
static void add_west_end(LookSet *set) {
    const float long_m = NORTH - SOUTH, boards = 1.35f, middle = 0.5f * (SOUTH + NORTH);
    const SetFace low = set_face_west(WEST, NORTH, boards);
    set_cover(set, &low, (Vec2){ long_m, boards }, &OLD_BOARDS);
    const SetFace high = set_face_west(WEST, NORTH, WALL_TOP_M);
    set_cover(set, &high, (Vec2){ long_m, WALL_TOP_M - boards }, &PLASTER);
    add_barred_window(set, &high, (Vec2){ 1.75f, 0.70f }, (Vec2){ 0.95f, 0.62f });
    for (int32_t i = 0; i < 4; i++) {
        const float y = SOUTH + long_m * (float)i / 3;
        set_box(set, (Vec3){ WEST - 0.04f, y - 0.5f * POST_M, 0.10f },
                (Vec3){ WEST + 0.06f, y + 0.5f * POST_M, WALL_TOP_M }, &POSTS, &POSTS);
    }
    for (int32_t i = 0; i < 2; i++) {
        const float up = i == 0 ? boards : WALL_TOP_M;
        set_box(set, (Vec3){ WEST - 0.05f, SOUTH, up - 0.06f },
                (Vec3){ WEST + 0.05f, NORTH, up + 0.06f }, &BEAMS, &BEAMS);
    }
    const float top = RIDGE_M - 0.2f;
    const Vec3 gable[4] = { { WEST, middle + 0.05f, top },
                            { WEST, middle - 0.05f, top },
                            { WEST, NORTH, WALL_TOP_M },
                            { WEST, SOUTH, WALL_TOP_M } };
    set_net(set, gable, 2, 2, false, &PLASTER);
    set_box(set, (Vec3){ WEST - 0.04f, middle - 0.06f, WALL_TOP_M },
            (Vec3){ WEST + 0.05f, middle + 0.06f, top }, &POSTS, &POSTS);
    /* wood for the winter under the eaves */
    set_box(set, (Vec3){ WEST - 0.36f, SOUTH + 0.35f, 0.08f },
            (Vec3){ WEST - 0.05f, SOUTH + 1.75f, 0.98f }, &LOG_ENDS, &LOGS);
}

static void add_barred_window(LookSet *set, const SetFace *wall, Vec2 at_m, Vec2 size_m) {
    enum { BARS = 6 };
    const Vec3 out = vec3_cross(wall->down, wall->right);
    SetFace face = *wall;
    face.at = vec3_add(vec3_add(wall->at, vec3_scale(out, 0.012f)),
                       vec3_add(vec3_scale(wall->right, at_m.x), vec3_scale(wall->down, at_m.y)));
    const SetWeave paper = { "#%H#", SET_SHOJI, { 0.052f, 0.080f }, 0.62f, 0.15f };
    const LampMark mark = look_lamps_mark(set);
    set_cover(set, &face, size_m, &paper);
    look_lamps_own(set, mark, 0); /* dark when the last room is */
    face.at = vec3_add(face.at, vec3_scale(out, 0.02f));
    for (int32_t i = 0; i <= BARS; i++) {
        SetFace bar = face;
        const float wide = i == 0 || i == BARS ? 0.07f : 0.05f;
        bar.at =
            vec3_add(face.at, vec3_scale(wall->right, size_m.x * (float)i / BARS - 0.5f * wide));
        set_cover(set, &bar, (Vec2){ wide, size_m.y }, &POSTS);
    }
    for (int32_t i = 0; i < 2; i++) {
        SetFace rail = face;
        rail.at = vec3_add(face.at, vec3_scale(wall->down, size_m.y * (float)i - 0.045f));
        set_cover(set, &rail, (Vec2){ size_m.x, 0.09f }, &BEAMS);
    }
}

/* What the open door shows: mats with dark borders, a low table with a cup and a bowl, a cushion,
 * an oil lamp in its paper box, a papered wall at the back. */
static void add_room(LookSet *set) {
    const float west = WEST + BAY_M, east = EAST, back = SOUTH + ROOM_DEEP_M;
    const SetFace ground = set_face_up(west, back, FLOOR_M);
    set_cover(set, &ground, (Vec2){ east - west, ROOM_DEEP_M }, &MATS);
    for (int32_t i = 1; i < 4; i++) { /* mats of 0.9 m */
        const SetFace edge = set_face_up(west, SOUTH + 0.85f * (float)i, FLOOR_M + 0.006f);
        set_cover(set, &edge, (Vec2){ east - west, 0.06f }, &MAT_EDGES);
    }
    const SetFace wall = set_face_south(west, back, WALL_TOP_M);
    const SetWeave papered = { "  .:' ", SET_PLASTER, { 0.08f, 0.12f }, 0.6f, 0.3f };
    set_cover(set, &wall, (Vec2){ east - west, WALL_TOP_M - FLOOR_M }, &papered);

    const Vec3 table = { -2.02f, SOUTH + 0.52f, FLOOR_M };
    const SetWeave board = { "=", SET_WOOD, { 0.065f, 0.085f }, 1.7f, 0.10f };
    set_box(set, vec3_add(table, (Vec3){ -0.36f, -0.22f, 0.22f }),
            vec3_add(table, (Vec3){ 0.36f, 0.22f, 0.29f }), &BEAMS, &board);
    add_tea(set, vec3_add(table, (Vec3){ 0, 0, 0.29f }));
    const SetWeave cloth = { "%#%", SET_RED, { 0.07f, 0.09f }, 1.0f, 0.2f };
    set_box(set, (Vec3){ -2.62f, SOUTH + 0.84f, FLOOR_M },
            (Vec3){ -2.18f, SOUTH + 1.26f, FLOOR_M + 0.07f }, &cloth, &cloth);
    add_oil_lamp(set, (Vec3){ -1.72f, SOUTH + 1.02f, FLOOR_M });
}

/* one pot and one cup */
static void add_tea(LookSet *set, Vec3 on) {
    static const Vec2 POT[] = { { 0.012f, 0.165f }, { 0.022f, 0.150f }, { 0.020f, 0.135f },
                                { 0.060f, 0.125f }, { 0.088f, 0.080f }, { 0.080f, 0.030f },
                                { 0.050f, 0.0f } };
    static const Vec2 CUP[] = { { 0.036f, 0.065f }, { 0.034f, 0.030f }, { 0.022f, 0.0f } };
    static const SetWeave IRON = { "%#", SET_STONE, { 0.034f, 0.040f }, 1.5f, 0.10f };
    static const SetWeave CHINA = { "#", SET_PLASTER, { 0.030f, 0.032f }, 1.3f, 0 };
    set_turned(set, vec3_add(on, (Vec3){ -0.10f, 0.02f, 0 }), POT, 7, 12, &IRON);
    set_turned(set, vec3_add(on, (Vec3){ 0.16f, -0.08f, 0 }), CUP, 3, 8, &CHINA);
    const SetFace rim = set_face_up(on.x + 0.16f, on.y - 0.08f, on.z + 0.068f);
    set_sign(set, &rim, &(SetSign){ { 0, 0 }, { 0.095f, 0.120f }, SET_PLASTER, 'O', 1.4f });
}

/* andon: paper in a frame of four posts that stand on a foot */
static void add_oil_lamp(LookSet *set, Vec3 foot) {
    const SetWeave paper = { "#@#8", SET_LANTERN, { 0.055f, 0.080f }, 1.15f, 0.10f };
    const float half = 0.115f;
    const LampMark mark = look_lamps_mark(set);
    set_box(set, vec3_add(foot, (Vec3){ -half, -half, 0.22f }),
            vec3_add(foot, (Vec3){ half, half, 0.58f }), &paper, &paper);
    const SetWeave post = { "|", SET_WOOD, { 0.030f, 0.075f }, 1.6f, 0.1f };
    for (int32_t i = 0; i < 4; i++) {
        const float x = (i & 1 ? half : -half), y = (i & 2 ? half : -half);
        set_box(set, vec3_add(foot, (Vec3){ x - 0.016f, y - 0.016f, 0 }),
                vec3_add(foot, (Vec3){ x + 0.016f, y + 0.016f, 0.60f }), &post, &post);
    }
    set_box(set, vec3_add(foot, (Vec3){ -half - 0.04f, -half - 0.04f, 0 }),
            vec3_add(foot, (Vec3){ half + 0.04f, half + 0.04f, 0.045f }), &BOARD_EDGE, &BOARD_EDGE);
    set_lamp(set, vec3_add(foot, (Vec3){ 0, 0, 0.40f }), 0.75f);
    look_lamps_is_in_room(set);
    look_lamps_own(set, mark, 0);
}

/* u: along the ridge as seen from outside; v: from the ridge down to the eaves */
static Vec3 roof_at(float u, float v, bool is_front) {
    const float middle = 0.5f * (SOUTH + NORTH), ends = powf(fabsf(2 * u - 1), 5);
    const float half = 0.5f * (NORTH - SOUTH) + EAVE_OUT_M;
    const float x = lerpf(WEST - GABLE_OUT_M, EAST + GABLE_OUT_M, is_front ? u : 1 - u);
    return (Vec3){ x, middle + (is_front ? -half : half) * v,
                   lerpf(RIDGE_M, EAVE_M, v) - 4 * SAG_M * v * (1 - v) +
                       LIFT_M * ends * (0.4f + v) };
}

/* Courses of tiles, a row of round ends along the eaves, and a thick ridge with a white line of
 * plaster and a demon's face at each end. */
static void add_roof(LookSet *set) {
    add_roof_sides(set);
    add_ridge_and_eaves(set);
    const SetWeave demon = { "@", SET_TILE, { 0.24f, 0.30f }, 1.8f, 0 };
    for (int32_t i = 0; i < 2; i++) {
        const Vec3 at = roof_at((float)i, 0, true);
        set_box(set, vec3_add(at, (Vec3){ -0.12f, -0.20f, -0.06f }),
                vec3_add(at, (Vec3){ 0.12f, 0.16f, 0.46f }), &demon, &demon);
    }
    add_gable_boards(set);
}

static void add_roof_sides(LookSet *set) {
    Vec3 points[ROOF_COLS * ROOF_ROWS];
    for (int32_t side = 0; side < 2; side++) {
        for (int32_t i = 0; i < ROOF_COLS * ROOF_ROWS; i++) {
            points[i] = roof_at((float)(i % ROOF_COLS) / (ROOF_COLS - 1),
                                (float)(i / ROOF_COLS) / (ROOF_ROWS - 1), side == 0);
        }
        if (side == 1) { /* it is never seen, but it throws a shadow */
            mesh_add_net(&set->mesh,
                         &(MeshNet){ points, ROOF_COLS, ROOF_ROWS, false, SET_TILE, MESH_KEPT });
            break;
        }
        const int32_t first = set->mesh.letter_count;
        set_net(set, points, ROOF_COLS, ROOF_ROWS, false, &TILES);
        for (int32_t i = first; i < set->mesh.letter_count; i++) { /* dimmer towards the eaves */
            const float high = (set->mesh.letters[i].pos.z - EAVE_M) / (RIDGE_M - EAVE_M);
            set->mesh.letters[i].place.y *= lerpf(0.50f, 1.15f, clampf(high, 0, 1));
        }
    }
}

static void add_ridge_and_eaves(LookSet *set) {
    static const SetWeave LINE = { "-", SET_PLASTER, { 0.100f, 0.060f }, 1.3f, 0.1f };
    Vec3 edge[2 * ROOF_COLS], rows[3][2 * ROOF_COLS], cap[2 * ROOF_COLS];
    for (int32_t col = 0; col < ROOF_COLS; col++) {
        const float u = (float)col / (ROOF_COLS - 1);
        const Vec3 low = roof_at(u, 1, true), high = roof_at(u, 0, true);
        edge[col] = vec3_add(low, (Vec3){ 0, -0.03f, 0.04f });
        edge[col + ROOF_COLS] = vec3_add(low, (Vec3){ 0, -0.03f, -0.11f });
        const float up_m[4] = { 0.30f, 0.20f, 0.14f, -0.06f };
        for (int32_t i = 0; i < 3; i++) {
            const float out = 0.13f + (i == 2 ? 0.03f : 0);
            rows[i][col] = vec3_add(high, (Vec3){ 0, -out, up_m[i] });
            rows[i][col + ROOF_COLS] = vec3_add(high, (Vec3){ 0, -out, up_m[i + 1] });
        }
        cap[col] = vec3_add(high, (Vec3){ 0, 0.13f, 0.30f });
        cap[col + ROOF_COLS] = vec3_add(high, (Vec3){ 0, -0.13f, 0.30f });
    }
    set_net(set, edge, ROOF_COLS, 2, false, &TILE_ENDS);
    set_net(set, cap, ROOF_COLS, 2, false, &RIDGE_ROWS);
    set_net(set, rows[0], ROOF_COLS, 2, false, &RIDGE_ROWS);
    set_net(set, rows[1], ROOF_COLS, 2, false, &LINE);
    set_net(set, rows[2], ROOF_COLS, 2, false, &RIDGE_ROWS);
}

/* the boards that close the gable, along the slope */
static void add_gable_boards(LookSet *set) {
    for (int32_t half = 0; half < 2; half++) {
        Vec3 barge[2 * ROOF_ROWS];
        for (int32_t row = 0; row < ROOF_ROWS; row++) {
            const float v = (float)row / (ROOF_ROWS - 1);
            const float along = half == 0 ? 1 - v : v;
            const Vec3 at = half == 0 ? roof_at(1, along, false) : roof_at(0, along, true);
            barge[row] = vec3_add(at, (Vec3){ -0.02f, 0, 0.02f });
            barge[row + ROOF_ROWS] = vec3_add(at, (Vec3){ -0.02f, 0, -0.20f });
        }
        set_net(set, barge, ROOF_ROWS, 2, false, &BEAMS);
    }
}

/* chochin: paper round hoops between two black rings, on a cord from the eaves */
static void add_lantern(LookSet *set, Vec3 at) {
    static const Vec2 PAPER[] = { { 0.083f, 0.218f },  { 0.135f, 0.165f },  { 0.158f, 0.075f },
                                  { 0.158f, -0.075f }, { 0.135f, -0.165f }, { 0.083f, -0.218f } };
    static const Vec2 LID[] = { { 0.01f, 0.270f }, { 0.090f, 0.266f }, { 0.090f, 0.210f } };
    static const Vec2 FOOT[] = { { 0.086f, -0.210f }, { 0.083f, -0.263f }, { 0.01f, -0.270f } };
    static const SetWeave HOOPS = { "#8@#", SET_LANTERN, { 0.056f, 0.082f }, 1.0f, 0.08f };
    static const SetWeave RINGS = { "=", SET_BEAM, { 0.060f, 0.070f }, 1.8f, 0.1f };
    static const SetWeave CORD = { "|", SET_STRAW, { 0.045f, 0.090f }, 1.6f, 0.1f };
    const LampMark mark = look_lamps_mark(set);
    set_turned(set, at, PAPER, 6, 14, &HOOPS);
    set_turned(set, at, LID, 3, 10, &RINGS);
    set_turned(set, at, FOOT, 3, 10, &RINGS);
    const float cord = EAVE_M + 0.10f - (at.z + LANTERN_HALF_M);
    const SetFace hung = set_face_south(at.x - 0.022f, at.y, EAVE_M + 0.10f);
    set_cover(set, &hung, (Vec2){ 0.045f, cord }, &CORD);
    set_lamp(set, at, 0.55f);
    look_lamps_hangs(set, EAVE_M + 0.10f - at.z);
    look_lamps_own(set, mark, 0);
}
