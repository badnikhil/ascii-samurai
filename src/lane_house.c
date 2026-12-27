#include "lane_house.h"

#include <math.h>

#include "hash.h"
#include "lane_roof.h"
#include "lane_room.h"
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
#define DOOR_TOP_M LANE_DOOR_TOP_M
#define WALL_TOP_M LANE_WALL_TOP_M
#define POST_M LANE_POST_M

#define EAVE_M LANE_EAVE_M

/* she walks under them (1.65 m and her hair), and over them are the eaves */
#define LANTERN_HALF_M 0.27f
#define LANTERN_OUT_M 0.74f /* at the edge of the roof: farther in it would hide them */
#define LANTERN_M (FLOOR_M + 1.86f + LANTERN_HALF_M)

#define KOSHI_M LANE_KOSHI_M /* the board at the foot of a paper door */
#define PANES_ACROSS 2
#define PANES_DOWN 5
#define BAR_M 0.036f
#define FRAME_M 0.075f

/* While she is inside the roof goes up and walls sink (cutaway.glsl), each box as a whole: at these
 * heights the house is in parts. */
#define OVER_DOORS_M (DOOR_TOP_M + 0.02f)
#define UNDER_GABLE_M (WALL_TOP_M + 0.08f)

#define OPEN_BAY LANE_DOOR_BAY /* its right door slides behind the left one */
#define WALL_BAY 0
#define IN_WALL 2.6f /* how bright that edge is: no light comes there */

static const SetWeave BOARDS = { "==#=H=#=", SET_WOOD, { 0.068f, 0.085f }, 1.0f, 0.12f };
static const SetWeave BOARD_EDGE = { "====-", SET_WOOD, { 0.075f, 0.10f }, 1.25f, 0.15f };
static const SetWeave OLD_BOARDS = { "||l|!:|i", SET_BEAM, { 0.080f, 0.125f }, 0.75f, 0.35f };
static const SetWeave POSTS = { "|l|H|I", SET_BEAM, { 0.055f, 0.110f }, 1.5f, 0.15f };
static const SetWeave PLASTER = { "::%:;:%.", SET_PLASTER, { 0.064f, 0.090f }, 1.7f, 0.12f };
static const SetWeave IN_PAPER = { "8#%", SET_PLASTER, { 0.048f, 0.056f }, 1.0f, 0.15f };
static const SetWeave IN_PLASTER = { "%#8%&", SET_PLASTER, { 0.050f, 0.056f }, 0.75f, 0.30f };
static const SetWeave STONES = { "oO%8o0", SET_STONE, { 0.070f, 0.090f }, 0.9f, 0.25f };
static const SetWeave LOG_ENDS = { "O@O0", SET_WOOD, { 0.135f, 0.135f }, 1.0f, 0.40f };
static const SetWeave LOGS = { "=-==~", SET_BEAM, { 0.080f, 0.135f }, 1.1f, 0.30f };

const Vec3 LANE_DOOR_M = { WEST + (OPEN_BAY + 0.75f) * BAY_M, SOUTH + 0.05f, FLOOR_M };
const Vec4 LANE_STEP_M = { WEST + (OPEN_BAY + 0.75f) * BAY_M - 0.68f, SOUTH - LANE_DECK_M - 0.56f, WEST + (OPEN_BAY + 0.75f) * BAY_M + 0.67f,
                           SOUTH - LANE_DECK_M - 0.04f };

static void add_frame(LookSet *set);
static void add_veranda(LookSet *set);
static void add_doors(LookSet *set);
static void add_sliding_door(LookSet *set);
static void add_edge(LookSet *set, Vec3 at, Vec2 size_m, float tone);
static void add_inner_side(LookSet *set);
static void add_inner_leaf(LookSet *set, float west, float y);
static SetFace face_north(float east, float y, float top);
static void add_cut_edges(LookSet *set);
static void add_shoji(LookSet *set, float west, float y);
static void add_paper_signs(LookSet *set, const SetFace *paper, Vec2 clear, int32_t seed);
static void add_shoji_bars(LookSet *set, const SetFace *bars, Vec2 size, float pane_m);
static float light_behind(Vec2 at_m);
static char dense_sign(float tone, uint32_t nth);
static void add_wall_bay(LookSet *set);
static void add_west_end(LookSet *set);
static void add_barred_window(LookSet *set, const SetFace *wall, Vec2 at_m, Vec2 size_m);

void lane_house_build(LookSet *set) {
    add_frame(set);
    add_veranda(set);
    add_doors(set);
    add_wall_bay(set);
    add_west_end(set);
    add_sliding_door(set); /* after the windows: they belong to the last lamp, and would slide too */
    lane_room_build(set);
    add_cut_edges(set);
    add_inner_side(set);
    lane_roof_build(set);
    lane_hang_lantern(set, (Vec3){ WEST + 1.5f * BAY_M, SOUTH - LANTERN_OUT_M, LANTERN_M },
                      EAVE_M + 0.10f);
    lane_hang_lantern(set, (Vec3){ WEST + 4.0f * BAY_M, SOUTH - LANTERN_OUT_M, LANTERN_M },
                      EAVE_M + 0.10f);
}

/* posts on stones carry the eaves; a beam lies on the doors */
static void add_frame(LookSet *set) {
    const float before = LANE_POST_Y_M;
    for (int32_t i = 0; i <= BAYS; i++) {
        const float x = WEST + BAY_M * (float)i;
        const Vec3 foot = { x - 0.5f * POST_M, SOUTH - 0.03f, FLOOR_M };
        const Vec2 size = { x + 0.5f * POST_M, SOUTH + 0.08f };
        set_box(set, foot, (Vec3){ size.x, size.y, DOOR_TOP_M }, &POSTS, &POSTS);
        set_box(set, (Vec3){ foot.x, foot.y, OVER_DOORS_M },
                (Vec3){ size.x, size.y, WALL_TOP_M }, &POSTS, &POSTS); /* goes with the roof */
        if (lane_house_has_post(i)) {
            const float at = lane_house_post_x(i);
            set_box(set, (Vec3){ at - 0.5f * POST_M, before - 0.5f * POST_M, 0.12f },
                    (Vec3){ at + 0.5f * POST_M, before + 0.5f * POST_M, EAVE_M }, &POSTS, &POSTS);
            set_box(set, (Vec3){ at - 0.17f, before - 0.17f, 0 },
                    (Vec3){ at + 0.17f, before + 0.15f, 0.13f }, &STONES, &STONES);
        }
    }
    set_box(set, (Vec3){ WEST, SOUTH - 0.05f, OVER_DOORS_M }, (Vec3){ EAST, SOUTH, 2.37f },
            &LANE_BEAMS, &LANE_BEAMS);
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
        if (bay == OPEN_BAY) {
            add_shoji(set, west, SOUTH + 0.02f);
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

static void add_sliding_door(LookSet *set) {
    const LampMark mark = look_lamps_mark(set);
    add_shoji(set, LANE_DOOR_M.x - 0.5f * LANE_DOOR_WIDE_M, LANE_DOOR_M.y);
    add_edge(set,
             (Vec3){ LANE_DOOR_M.x - 0.5f * LANE_DOOR_WIDE_M, LANE_DOOR_M.y + 0.03f,
                     DOOR_TOP_M + 0.004f },
             (Vec2){ LANE_DOOR_WIDE_M, 0.03f }, IN_WALL);
    add_inner_leaf(set, LANE_DOOR_M.x - 0.5f * LANE_DOOR_WIDE_M, LANE_DOOR_M.y + 0.03f);
    look_lamps_slides(set, mark);
}

/* The upper edges of the walls, which only she who is inside sees: their wood, pale and whole. */
static void add_edge(LookSet *set, Vec3 at, Vec2 size_m, float tone) {
    const SetWeave GRAIN = { "#", SET_STRAW, { 0.060f, 0.055f }, tone, 0.06f };
    const SetFace edge = set_face_up(at.x, at.y, at.z);
    set_cover(set, &edge, size_m, &GRAIN);
}

static void add_cut_edges(LookSet *set) {
    const float door_west = LANE_DOOR_M.x - 0.5f * LANE_DOOR_WIDE_M,
                door_east = door_west + LANE_DOOR_WIDE_M, top = DOOR_TOP_M + 0.004f;
    add_edge(set, (Vec3){ WEST, SOUTH + 0.075f, top }, (Vec2){ door_west - WEST, 0.055f }, IN_WALL);
    add_edge(set, (Vec3){ door_east, SOUTH + 0.075f, top }, (Vec2){ EAST - door_east, 0.055f },
             IN_WALL);
    add_edge(set, (Vec3){ WEST - 0.05f, NORTH, WALL_TOP_M + 0.062f },
             (Vec2){ 0.11f, NORTH - SOUTH - LANE_WALL_M }, IN_WALL);
}

/* The south wall as she sees it from the fire, whose light and shadows lie on its paper. */
static void add_inner_side(LookSet *set) {
    for (int32_t leaf = 2; leaf < 2 * BAYS; leaf++) {
        if (leaf != 2 * OPEN_BAY + 1) { /* the right one of a bay runs behind the left one */
            add_inner_leaf(set, WEST + 0.5f * BAY_M * (float)leaf,
                           SOUTH + (leaf % 2 == 0 ? 0.045f : 0.080f));
        }
    }
    const SetFace over = face_north(EAST - LANE_WALL_M, SOUTH + 0.082f, WALL_TOP_M - 0.01f);
    const Vec2 size = { EAST - WEST - 2 * LANE_WALL_M, WALL_TOP_M - DOOR_TOP_M - 0.16f };
    set_signs(set, &over, size, &IN_PLASTER);
    const SetFace lintel = face_north(EAST - LANE_WALL_M, SOUTH + 0.084f, DOOR_TOP_M + 0.13f);
    set_signs(set, &lintel, (Vec2){ size.x, 0.11f }, &LANE_BEAMS);
    const SetFace bay = face_north(WEST + BAY_M, SOUTH + 0.060f, DOOR_TOP_M);
    set_signs(set, &bay, (Vec2){ BAY_M - LANE_WALL_M, DOOR_TOP_M - FLOOR_M }, &IN_PLASTER);
}

static void add_inner_leaf(LookSet *set, float west, float y) {
    const float wide = 0.5f * BAY_M, high = DOOR_TOP_M - FLOOR_M;
    const SetFace door = face_north(west + wide, y, DOOR_TOP_M);
    const Vec2 pane = { (wide - 2 * FRAME_M) / PANES_ACROSS,
                        (high - KOSHI_M - 2 * FRAME_M) / PANES_DOWN };
    for (int32_t i = 0; i < PANES_DOWN * PANES_ACROSS; i++) {
        const float across = FRAME_M + pane.x * (float)(i % PANES_ACROSS) + 0.5f * BAR_M;
        const float down = FRAME_M + pane.y * (float)(i / PANES_ACROSS) + 0.5f * BAR_M;
        const SetFace paper = face_north(west + wide - across, y, DOOR_TOP_M - down);
        set_signs(set, &paper, (Vec2){ pane.x - BAR_M, pane.y - BAR_M }, &IN_PAPER);
    }
    add_shoji_bars(set, &door, (Vec2){ wide, high }, pane.y);
    const SetFace board = face_north(west + wide - FRAME_M, y, FLOOR_M + KOSHI_M);
    set_signs(set, &board, (Vec2){ wide - 2 * FRAME_M, KOSHI_M - FRAME_M }, &OLD_BOARDS);
}

/* it looks to the north */
static SetFace face_north(float east, float y, float top) {
    return (SetFace){ { east, y, top }, { -1, 0, 0 }, { 0, 0, -1 } };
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
    enum { ACROSS = 8, DOWN = 5 }; /* so small that a shadow on them has a shape */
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

/* How bright the paper is at (x, up): the fire and the oil lamp stand low in the room. What stands
 * before them throws a true shadow on it: letter_lamps.glsl. */
static float light_behind(Vec2 at_m) {
    static const Vec4 LAMPS[] = { { -0.40f, 0.95f, 1.55f, 0.85f },
                                  { -4.80f, 0.95f, 0.80f, 0.70f },
                                  { -2.60f, 1.00f, 0.90f, 0.45f } }; /* x, up, how far, how much */
    float light = 0.42f;
    for (int32_t i = 0; i < 3; i++) {
        const float x = (at_m.x - LAMPS[i].x) / LAMPS[i].z, up = (at_m.y - LAMPS[i].y) / 0.75f;
        light += LAMPS[i].w * expf(-(x * x + up * up));
    }
    return light;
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
            (Vec3){ WEST + BAY_M, SOUTH, FLOOR_M + boards + 0.05f }, &LANE_BEAMS, &LANE_BEAMS);
    add_barred_window(set, &wall, (Vec2){ 0.45f, 0.22f }, (Vec2){ 0.75f, 0.52f });
}

/* boards below, plaster above between the posts, up to the gable */
static void add_west_end(LookSet *set) {
    const float long_m = NORTH - SOUTH - LANE_WALL_M, boards = 1.35f, middle = 0.5f * (SOUTH + NORTH);
    const SetFace low = set_face_west(WEST, NORTH, boards);
    set_cover(set, &low, (Vec2){ long_m, boards }, &OLD_BOARDS);
    const SetFace high = set_face_west(WEST, NORTH, WALL_TOP_M);
    set_cover(set, &high, (Vec2){ long_m, WALL_TOP_M - boards }, &PLASTER);
    add_barred_window(set, &high, (Vec2){ 1.75f, 0.70f }, (Vec2){ 0.95f, 0.62f });
    for (int32_t i = 0; i < 4; i++) {
        const float y = NORTH - long_m * (float)i / 3 + (i == 3 ? 0.5f * POST_M + 0.01f : 0);
        set_box(set, (Vec3){ WEST - 0.04f, y - 0.5f * POST_M, 0.10f },
                (Vec3){ WEST + 0.06f, y + 0.5f * POST_M, WALL_TOP_M }, &POSTS, &POSTS);
    }
    for (int32_t i = 0; i < 2; i++) {
        const float up = i == 0 ? boards : WALL_TOP_M;
        set_box(set, (Vec3){ WEST - 0.05f, SOUTH + LANE_WALL_M, up - 0.06f },
                (Vec3){ WEST + 0.05f, NORTH, up + 0.06f }, &LANE_BEAMS, &LANE_BEAMS);
    }
    const float top = LANE_RIDGE_M - 0.2f;
    const Vec3 gable[4] = { { WEST, middle + 0.05f, top },
                            { WEST, middle - 0.05f, top },
                            { WEST, NORTH, UNDER_GABLE_M },
                            { WEST, SOUTH, UNDER_GABLE_M } };
    set_net(set, gable, 2, 2, false, &PLASTER);
    set_box(set, (Vec3){ WEST - 0.04f, middle - 0.06f, UNDER_GABLE_M },
            (Vec3){ WEST + 0.05f, middle + 0.06f, top }, &POSTS, &POSTS);
    /* wood for the winter under the eaves */
    set_box(set, (Vec3){ WEST - 0.36f, SOUTH + 0.35f, 0.08f },
            (Vec3){ WEST - 0.07f, SOUTH + 1.75f, 0.98f }, &LOG_ENDS, &LOGS);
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
        set_cover(set, &rail, (Vec2){ size_m.x, 0.09f }, &LANE_BEAMS);
    }
}

/* chochin: paper round hoops between two black rings */
void lane_hang_lantern(LookSet *set, Vec3 at, float hook_m) {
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
    const float cord = hook_m - (at.z + LANTERN_HALF_M);
    const SetFace hung = set_face_south(at.x - 0.022f, at.y, hook_m);
    set_cover(set, &hung, (Vec2){ 0.045f, cord }, &CORD);
    set_lamp(set, at, 0.55f);
    look_lamps_hangs(set, hook_m - at.z);
    look_lamps_own(set, mark, 0);
}
