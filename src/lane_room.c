#include "lane_room.h"

#include "hash.h"
#include "lane_house.h"
#include "lane_roof.h"
#include "look_lamps.h"
#include "set_build.h"

#define WEST (LANE_HOUSE_WEST_M + LANE_WALL_M)
#define EAST (LANE_HOUSE_EAST_M - LANE_WALL_M)
#define SOUTH (LANE_HOUSE_SOUTH_M + LANE_WALL_M)
#define NORTH (LANE_HOUSE_NORTH_M - LANE_WALL_M)
#define FLOOR_M LANE_FLOOR_M
#define TOP_M LANE_WALL_TOP_M
#define UNDER_ROOF_M 3.42f /* so high the walls go on behind the eaves: no light gets out there */
#define UPPER_FROM_M (TOP_M + 0.08f)
#define BOARD_M 0.25f
#define MATS_TO_M -1.85f /* from the west wall; the fire has boards round it */
#define FRAME_M 0.10f /* of the hearth */
#define FIRE_M 0.80f /* from where its light comes */

static const SetWeave BOARDS = { "=-=~==-", SET_WOOD, { 0.085f, 0.070f }, 0.85f, 0.35f };
static const SetWeave MATS = { "=", SET_TATAMI, { 0.052f, 0.044f }, 1.60f, 0.06f };
static const SetWeave MAT_EDGES = { "#", SET_INDIGO, { 0.048f, 0.048f }, 2.6f, 0.0f };
static const SetWeave FRAME = { "=H=", SET_WOOD, { 0.070f, 0.080f }, 1.6f, 0.10f };
static const SetWeave POSTS = { "|l|H|I", SET_BEAM, { 0.055f, 0.110f }, 1.6f, 0.15f };
static const SetWeave PANELS = { "||l|!|H|", SET_BEAM, { 0.062f, 0.110f }, 1.6f, 0.40f };
static const SetWeave PLASTER = { "%#8%&", SET_PLASTER, { 0.050f, 0.056f }, 0.75f, 0.30f };
static const SetWeave IRON = { "%#", SET_STONE, { 0.040f, 0.046f }, 1.1f, 0.10f };
static const SetWeave EDGE = { "#", SET_STRAW, { 0.060f, 0.055f }, 2.6f, 0.06f };

const LaneThing LANE_THINGS_M[LANE_THINGS] = { { { -3.35f, 6.02f, -2.35f, 6.46f }, 0.86f },
                                               { { 0.46f, 5.62f, 1.44f, 6.44f }, 0.40f },
                                               { { -2.55f, 5.20f, -1.90f, 5.64f }, 0.29f },
                                               { { -4.55f, 5.93f, -4.25f, 6.23f }, 0.60f },
                                               { { -6.30f, 6.00f, -4.85f, 6.50f }, 0.14f } };

static void add_floor(LookSet *set);
static void add_walls(LookSet *set);
static void add_hearth(LookSet *set);
static void add_kettle(LookSet *set, Vec3 at);
static void add_chest(LookSet *set, const LaneThing *thing);
static void add_bedding(LookSet *set, const LaneThing *thing);
static void add_table(LookSet *set, const LaneThing *thing);
static void add_tea(LookSet *set, Vec3 on);
static void add_oil_lamp(LookSet *set, Vec3 foot);
static void add_cushion(LookSet *set, Vec2 at);
static void add_alcove(LookSet *set, const LaneThing *thing);
static void add_scroll(LookSet *set, float middle);

void lane_room_build(LookSet *set) {
    const Vec2 fire = LANE_HEARTH_M;
    const Vec4 lamp = LANE_THINGS_M[3].at;
    add_floor(set);
    add_walls(set);
    add_hearth(set);
    add_kettle(set, (Vec3){ fire.x, fire.y, LANE_KETTLE_M });
    add_chest(set, &LANE_THINGS_M[0]);
    add_bedding(set, &LANE_THINGS_M[1]);
    add_table(set, &LANE_THINGS_M[2]);
    add_cushion(set, (Vec2){ fire.x + LANE_SEAT_M, fire.y });
    add_cushion(set, (Vec2){ fire.x - LANE_SEAT_M, fire.y });
    add_cushion(set, (Vec2){ fire.x, fire.y - LANE_SEAT_M });
    add_alcove(set, &LANE_THINGS_M[4]);
    add_oil_lamp(set, (Vec3){ 0.5f * (lamp.x + lamp.z), 0.5f * (lamp.y + lamp.w), FLOOR_M });
}

/* long boards, each of its own shade, round the hole of the hearth */
static void add_floor(LookSet *set) {
    const Vec2 fire = LANE_HEARTH_M;
    const float half = LANE_HEARTH_HALF_M;
    const int32_t boards = (int32_t)roundf((NORTH - SOUTH) / BOARD_M);
    for (int32_t i = 0; i < boards; i++) {
        const float north = SOUTH + BOARD_M * (float)(i + 1), middle = north - 0.5f * BOARD_M;
        const bool is_cut = fabsf(middle - fire.y) < half;
        const float ends[3][2] = { { WEST, is_cut ? fire.x - half : EAST },
                                   { fire.x + half, EAST } };
        for (int32_t part = 0; part < (is_cut ? 2 : 1); part++) {
            SetWeave board = BOARDS;
            board.tone *= 0.55f + 0.75f * hash_unit(i, part, 11);
            const SetFace face = set_face_up(ends[part][0], north, FLOOR_M);
            const float long_m = ends[part][1] - ends[part][0];
            set_body(set, &face, (Vec2){ long_m, BOARD_M }, SET_WOOD);
            set_signs(set, &face, (Vec2){ long_m, BOARD_M - 0.045f }, &board);
        }
    }
    /* mats of 0.88 m, two in a row, bound in dark cloth along their sides; at their ends a gap */
    const float mat_m = (NORTH - SOUTH) / 4, long_m = 0.5f * (MATS_TO_M - WEST), gap = 0.03f;
    for (int32_t i = 0; i < 8; i++) {
        const float north = SOUTH + mat_m * (float)(i / 2 + 1), west = WEST + long_m * (float)(i % 2);
        const SetFace mat = set_face_up(west, north, FLOOR_M + 0.012f);
        set_body(set, &mat, (Vec2){ long_m, mat_m }, SET_TATAMI);
        const SetFace weave = set_face_up(west + gap, north - 0.06f, FLOOR_M + 0.012f);
        set_signs(set, &weave, (Vec2){ long_m - 2 * gap, mat_m - 0.12f }, &MATS);
        for (int32_t side = 0; side < 2; side++) {
            const SetFace edge = set_face_up(
                west + gap, north - (side == 0 ? 0.008f : mat_m - 0.056f), FLOOR_M + 0.013f);
            set_signs(set, &edge, (Vec2){ long_m - 2 * gap, 0.048f }, &MAT_EDGES);
        }
    }
    const SetFace sill = set_face_up(LANE_HOUSE_WEST_M, SOUTH, FLOOR_M); /* the groove */
    set_cover(set, &sill, (Vec2){ LANE_HOUSE_EAST_M - LANE_HOUSE_WEST_M, LANE_WALL_M }, &FRAME);
}

/* The two that the camera sees from inside: panels below, plaster above, posts and rails. Their
 * upper edge is that of the cut. Behind the eaves plain bodies keep the light in. */
static void add_walls(LookSet *set) {
    const float long_m = EAST - WEST, deep_m = NORTH - SOUTH, panels = 0.95f;
    const SetFace north = set_face_south(WEST, NORTH, TOP_M),
                  north_low = set_face_south(WEST, NORTH - 0.01f, FLOOR_M + panels),
                  east = set_face_west(EAST, NORTH, TOP_M),
                  east_low = set_face_west(EAST - 0.01f, NORTH, FLOOR_M + panels);
    set_cover(set, &north, (Vec2){ long_m, TOP_M - FLOOR_M - panels }, &PLASTER);
    set_cover(set, &north_low, (Vec2){ long_m, panels }, &PANELS);
    set_cover(set, &east, (Vec2){ deep_m, TOP_M - FLOOR_M - panels }, &PLASTER);
    set_cover(set, &east_low, (Vec2){ deep_m, panels }, &PANELS);
    for (int32_t i = 0; i <= LANE_HOUSE_BAYS; i++) {
        const float x = lerpf(WEST + 0.05f, EAST - 0.05f, (float)i / LANE_HOUSE_BAYS);
        set_box(set, (Vec3){ x - 0.055f, NORTH - 0.05f, FLOOR_M },
                (Vec3){ x + 0.055f, NORTH, TOP_M }, &POSTS, &POSTS);
    }
    for (int32_t i = 0; i < 3; i++) {
        const float y = lerpf(SOUTH + 0.05f, NORTH - 0.05f, 0.5f * (float)i);
        set_box(set, (Vec3){ EAST - 0.05f, y - 0.055f, FLOOR_M },
                (Vec3){ EAST, y + 0.055f, TOP_M }, &POSTS, &POSTS);
    }
    const float rails[2] = { FLOOR_M + panels, LANE_DOOR_TOP_M };
    for (int32_t i = 0; i < 2; i++) {
        set_box(set, (Vec3){ WEST, NORTH - 0.06f, rails[i] - 0.05f },
                (Vec3){ EAST, NORTH, rails[i] + 0.05f }, &LANE_BEAMS, &LANE_BEAMS);
        set_box(set, (Vec3){ EAST - 0.06f, SOUTH, rails[i] - 0.05f },
                (Vec3){ EAST, NORTH, rails[i] + 0.05f }, &LANE_BEAMS, &LANE_BEAMS);
    }
    const SetFace north_edge = set_face_up(WEST, LANE_HOUSE_NORTH_M, TOP_M - 0.002f),
                  east_edge = set_face_up(EAST, LANE_HOUSE_NORTH_M, TOP_M - 0.002f);
    set_cover(set, &north_edge, (Vec2){ long_m, LANE_WALL_M + 0.05f }, &EDGE);
    set_cover(set, &east_edge, (Vec2){ LANE_WALL_M, deep_m + LANE_WALL_M }, &EDGE);
    const float under = UNDER_ROOF_M, full = LANE_HOUSE_EAST_M - LANE_HOUSE_WEST_M;
    /* above and below apart: the upper ones go with the roof */
    const SetFace behind[4] = {
        set_face_south(LANE_HOUSE_WEST_M, LANE_HOUSE_NORTH_M, under),
        set_face_south(LANE_HOUSE_WEST_M, LANE_HOUSE_SOUTH_M + 0.05f, under),
        set_face_west(LANE_HOUSE_EAST_M, LANE_HOUSE_NORTH_M, under),
        set_face_south(WEST, LANE_HOUSE_NORTH_M, TOP_M),
    };
    const float deep = LANE_HOUSE_NORTH_M - LANE_HOUSE_SOUTH_M;
    set_body(set, &behind[0], (Vec2){ full, under - UPPER_FROM_M }, SET_BEAM);
    set_body(set, &behind[1], (Vec2){ full, under - UPPER_FROM_M }, SET_BEAM);
    set_body(set, &behind[2], (Vec2){ deep, under - UPPER_FROM_M }, SET_BEAM);
    set_body(set, &behind[3], (Vec2){ full - LANE_WALL_M, TOP_M }, SET_BEAM);
    const float ridge = LANE_RIDGE_M - 0.2f, x = LANE_HOUSE_EAST_M,
                middle = 0.5f * (LANE_HOUSE_SOUTH_M + LANE_HOUSE_NORTH_M);
    const Vec3 gable[4] = { { x, middle + 0.05f, ridge },
                            { x, middle - 0.05f, ridge },
                            { x, LANE_HOUSE_NORTH_M, under },
                            { x, LANE_HOUSE_SOUTH_M, under } };
    mesh_add_net(&set->mesh, &(MeshNet){ gable, 2, 2, false, SET_BEAM, MESH_KEPT });
    const SetFace end = set_face_west(x, LANE_HOUSE_NORTH_M, TOP_M);
    set_body(set, &end, (Vec2){ deep - LANE_WALL_M, TOP_M }, SET_BEAM);
}

/* A frame of oak flush with the floor, a pit of ash with embers, three logs that lean together. */
static void add_hearth(LookSet *set) {
    static const SetWeave ASH = { ".:,;.:~", SET_STONE, { 0.055f, 0.070f }, 1.0f, 0.35f };
    static const SetWeave CHAR = { "%#=%", SET_BEAM, { 0.045f, 0.050f }, 1.3f, 0.35f };
    const Vec2 at = LANE_HEARTH_M;
    const float half = LANE_HEARTH_HALF_M, in = half - FRAME_M, top = FLOOR_M + 0.03f;
    set_box(set, (Vec3){ at.x - half, at.y + in, FLOOR_M - 0.02f },
            (Vec3){ at.x + half, at.y + half, top }, &FRAME, &FRAME);
    set_box(set, (Vec3){ at.x - half, at.y - half, FLOOR_M - 0.02f },
            (Vec3){ at.x + half, at.y - in, top }, &FRAME, &FRAME);
    set_box(set, (Vec3){ at.x - half, at.y - in, FLOOR_M - 0.02f },
            (Vec3){ at.x - in, at.y + in, top }, &FRAME, &FRAME);
    set_box(set, (Vec3){ at.x + in, at.y - in, FLOOR_M - 0.02f },
            (Vec3){ at.x + half, at.y + in, top }, &FRAME, &FRAME);
    const SetFace ash = set_face_up(at.x - in, at.y + in, LANE_ASH_M);
    set_cover(set, &ash, (Vec2){ 2 * in, 2 * in }, &ASH);
    const SetFace north = set_face_south(at.x - in, at.y + in, FLOOR_M),
                  east = set_face_west(at.x + in, at.y + in, FLOOR_M);
    set_cover(set, &north, (Vec2){ 2 * in, FLOOR_M - LANE_ASH_M }, &CHAR);
    set_cover(set, &east, (Vec2){ 2 * in, FLOOR_M - LANE_ASH_M }, &CHAR);
    for (int32_t i = 0; i < 3; i++) {
        const float turn = TAU_F * ((float)i / 3 + 0.06f);
        const Vec3 way = { cosf(turn), sinf(turn), 0 };
        const Vec3 foot = { at.x + 0.30f * way.x, at.y + 0.30f * way.y, LANE_ASH_M + 0.035f };
        const Vec3 tip = { at.x + 0.05f * way.x, at.y + 0.05f * way.y, LANE_ASH_M + 0.085f };
        const Vec3 along = vec3_norm(vec3_sub(tip, foot));
        const Vec3 aside = vec3_norm(vec3_cross((Vec3){ 0, 0, 1 }, along));
        const Vec3 over = vec3_cross(along, aside);
        const float r = 0.036f;
        const MeshRing rings[2] = { { foot, vec3_scale(aside, r), vec3_scale(over, r) },
                                    { tip, vec3_scale(aside, r), vec3_scale(over, r) } };
        Vec3 points[2 * 8];
        mesh_net_round(rings, 2, 8, points);
        set_net(set, points, 8, 2, true, &CHAR);
    }
    set_lamp(set, (Vec3){ at.x, at.y, FIRE_M }, 2.2f);
    look_lamps_is_hearth(set);
}

/* of iron, on a hook that hangs from the beams */
static void add_kettle(LookSet *set, Vec3 at) {
    static const Vec2 POT[] = { { 0.012f, 0.215f }, { 0.024f, 0.200f }, { 0.020f, 0.185f },
                                { 0.075f, 0.172f }, { 0.122f, 0.120f }, { 0.128f, 0.060f },
                                { 0.095f, 0.0f } };
    static const SetWeave ROD = { "|", SET_BEAM, { 0.030f, 0.090f }, 2.4f, 0.10f };
    static const SetWeave BAIL = { "(", SET_STONE, { 0.045f, 0.070f }, 1.3f, 0 };
    set_turned(set, at, POT, 7, 12, &IRON);
    const float hook = at.z + 0.36f;
    set_box(set, (Vec3){ at.x - 0.013f, at.y - 0.013f, hook },
            (Vec3){ at.x + 0.013f, at.y + 0.013f, TOP_M - 0.01f }, &ROD, &ROD);
    const SetFace face = set_face_south(at.x, at.y, at.z + 0.34f);
    static const Vec2 BOW[] = { { -0.105f, 0.17f }, { -0.085f, 0.09f }, { -0.040f, 0.03f },
                                { 0.040f, 0.03f },  { 0.085f, 0.09f },  { 0.105f, 0.17f } };
    static const char SIGNS[] = "(/--\\)";
    for (int32_t i = 0; i < 6; i++) {
        set_sign(set, &face, &(SetSign){ BOW[i], BAIL.cell_m, SET_STONE, SIGNS[i], BAIL.tone });
    }
}

/* three drawers with an iron pull each */
static void add_chest(LookSet *set, const LaneThing *thing) {
    static const SetWeave FRONT = { "=H==", SET_WOOD, { 0.070f, 0.085f }, 1.0f, 0.10f };
    const Vec3 low = { thing->at.x, thing->at.y, FLOOR_M },
               high = { thing->at.z, thing->at.w, FLOOR_M + thing->high_m };
    set_box(set, low, high, &FRONT, &FRAME);
    const SetFace front = set_face_south(low.x, low.y - 0.012f, high.z);
    for (int32_t i = 0; i <= 3; i++) {
        SetFace rail = front;
        rail.at.z -= (thing->high_m - 0.05f) * (float)i / 3;
        set_cover(set, &rail, (Vec2){ high.x - low.x, 0.05f }, &LANE_BEAMS);
        for (int32_t side = 0; side < 2 && i < 3; side++) {
            const Vec2 at = { (0.25f + 0.5f * (float)side) * (high.x - low.x), 0.16f };
            set_sign(set, &rail, &(SetSign){ at, { 0.10f, 0.09f }, SET_STONE, 'o', 1.9f });
        }
    }
}

/* folded for the day: two mattresses, a cover of indigo, a pillow of buckwheat */
static void add_bedding(LookSet *set, const LaneThing *thing) {
    static const SetWeave LAYERS[3] = { { "%#%8", SET_PLASTER, { 0.070f, 0.080f }, 0.75f, 0.10f },
                                        { "%8%#", SET_PLASTER, { 0.070f, 0.080f }, 0.60f, 0.10f },
                                        { "#x#+", SET_INDIGO, { 0.075f, 0.080f }, 2.0f, 0.20f } };
    static const SetWeave PILLOW = { "8%", SET_RED, { 0.060f, 0.070f }, 1.5f, 0.10f };
    const Vec4 at = thing->at;
    const float thick = (thing->high_m - 0.10f) / 3;
    for (int32_t i = 0; i < 3; i++) {
        const float in = 0.03f * (float)(i == 1);
        set_box(set, (Vec3){ at.x + in, at.y + in, FLOOR_M + thick * (float)i },
                (Vec3){ at.z - in, at.w, FLOOR_M + thick * (float)(i + 1) - 0.01f }, &LAYERS[i],
                &LAYERS[i]);
    }
    const float top = FLOOR_M + 3 * thick;
    set_box(set, (Vec3){ at.x + 0.35f, at.w - 0.34f, top },
            (Vec3){ at.x + 0.85f, at.w - 0.12f, top + 0.10f }, &PILLOW, &PILLOW);
}

static void add_table(LookSet *set, const LaneThing *thing) {
    static const SetWeave TOP = { "=", SET_WOOD, { 0.065f, 0.085f }, 1.5f, 0.10f };
    const Vec4 at = thing->at;
    const float top = FLOOR_M + thing->high_m;
    set_box(set, (Vec3){ at.x, at.y, top - 0.06f }, (Vec3){ at.z, at.w, top }, &LANE_BEAMS, &TOP);
    for (int32_t i = 0; i < 4; i++) {
        const float x = i & 1 ? at.z - 0.05f : at.x, y = i & 2 ? at.w - 0.05f : at.y;
        set_box(set, (Vec3){ x, y, FLOOR_M }, (Vec3){ x + 0.05f, y + 0.05f, top - 0.06f }, &POSTS,
                &POSTS);
    }
    add_tea(set, (Vec3){ 0.5f * (at.x + at.z), 0.5f * (at.y + at.w), top });
}

/* a flat square of padded cloth, a little askew as somebody left it */
static void add_cushion(LookSet *set, Vec2 at) {
    static const SetWeave CLOTH = { "%#%&", SET_RED, { 0.060f, 0.070f }, 0.85f, 0.20f };
    set_box(set, (Vec3){ at.x - 0.29f, at.y - 0.27f, FLOOR_M },
            (Vec3){ at.x + 0.29f, at.y + 0.27f, FLOOR_M + 0.035f }, &CLOTH, &CLOTH);
}

/* A raised floor, a scroll on the wall over it, and on a stand two swords, the long one above. */
static void add_alcove(LookSet *set, const LaneThing *thing) {
    static const SetWeave SHEATHS[2] = { { "=", SET_RED, { 0.050f, 0.060f }, 2.0f, 0.10f },
                                         { "=", SET_INDIGO, { 0.050f, 0.060f }, 3.0f, 0.10f } };
    static const SetWeave HILT = { "x", SET_PLASTER, { 0.040f, 0.055f }, 1.0f, 0.10f };
    const Vec4 at = thing->at;
    const float top = FLOOR_M + thing->high_m, middle = at.x + 0.98f, y = at.y + 0.20f;
    set_box(set, (Vec3){ at.x, at.y, FLOOR_M }, (Vec3){ at.z, at.w, top }, &FRAME, &BOARDS);
    set_box(set, (Vec3){ at.z - 0.10f, at.y, FLOOR_M }, (Vec3){ at.z, at.y + 0.10f, TOP_M - 0.01f },
            &POSTS, &POSTS);
    add_scroll(set, at.x + 0.42f);
    for (int32_t i = 0; i < 2; i++) {
        const float x = middle + (i == 0 ? -0.20f : 0.16f);
        set_box(set, (Vec3){ x, y - 0.03f, top }, (Vec3){ x + 0.05f, y + 0.06f, top + 0.46f },
                &LANE_BEAMS, &LANE_BEAMS);
        const float half = i == 0 ? 0.40f : 0.28f, up = top + (i == 0 ? 0.40f : 0.20f);
        set_box(set, (Vec3){ middle - half, y - 0.07f, up }, (Vec3){ middle + half, y - 0.03f, up + 0.05f },
                &SHEATHS[i], &SHEATHS[i]);
        set_box(set, (Vec3){ middle - half - 0.22f, y - 0.07f, up },
                (Vec3){ middle - half, y - 0.03f, up + 0.045f }, &HILT, &HILT);
    }
}

/* pale paper between two bands of cloth, three signs in ink */
static void add_scroll(LookSet *set, float middle) {
    static const SetWeave PAPER = { "8#", SET_PLASTER, { 0.040f, 0.048f }, 1.5f, 0.05f };
    static const SetWeave BAND = { "#", SET_INDIGO, { 0.045f, 0.050f }, 2.4f, 0.05f };
    const float y = NORTH - 0.07f, high = 1.35f, top = FLOOR_M + 0.55f + high, half = 0.21f;
    const SetFace all = set_face_south(middle - half, y, top);
    set_body(set, &all, (Vec2){ 2 * half, high }, SET_BEAM);
    for (int32_t i = 0; i < 2; i++) {
        const SetFace band = set_face_south(middle - half, y, top - (i == 0 ? 0 : high - 0.15f));
        set_signs(set, &band, (Vec2){ 2 * half, 0.15f }, &BAND);
        const SetFace side = set_face_south(middle - half + (i == 0 ? 0 : 0.29f), y, top - 0.16f);
        set_signs(set, &side, (Vec2){ 0.13f, high - 0.32f }, &PAPER);
    }
    for (int32_t i = 0; i < 3; i++) {
        const Vec2 at = { half, 0.36f + 0.32f * (float)i };
        set_sign(set, &all, &(SetSign){ at, { 0.15f, 0.27f }, SET_PLASTER, "$&%"[i], 1.7f });
    }
}

/* one pot and one cup */
static void add_tea(LookSet *set, Vec3 on) {
    static const Vec2 POT[] = { { 0.012f, 0.165f }, { 0.022f, 0.150f }, { 0.020f, 0.135f },
                                { 0.060f, 0.125f }, { 0.088f, 0.080f }, { 0.080f, 0.030f },
                                { 0.050f, 0.0f } };
    static const Vec2 CUP[] = { { 0.036f, 0.065f }, { 0.034f, 0.030f }, { 0.022f, 0.0f } };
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
            vec3_add(foot, (Vec3){ half + 0.04f, half + 0.04f, 0.045f }), &BOARDS, &BOARDS);
    set_lamp(set, vec3_add(foot, (Vec3){ 0, 0, 0.40f }), 0.75f);
    look_lamps_is_in_room(set);
    look_lamps_own(set, mark, 0);
}
