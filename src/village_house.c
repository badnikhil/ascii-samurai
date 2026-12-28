/* a house as it is built: stones, posts on them, beams across the posts, walls and doors between,
 * and a roof of thatch or tiles. Heights are over its floor. */
#include <math.h>

#include "village_faces.h"

#define POST_HALF_M 0.075f
#define POST_OUT_M 0.045f /* it stands so far before the wall */
#define STONE_HALF_M 0.17f
#define STONE_UP_M 0.13f
#define SILL_M 0.13f
#define DOOR_UP_M HOUSE_DOOR_UP_M
#define RAIL_M 0.11f
#define BOARDS_UP_M 0.95f
#define DECK_THICK_M 0.09f
#define FLAT_STONE_UP_M 0.07f
#define FLAT_STONE_LAYERS 4
#define CROSS_EVERY_M 1.05f
#define TILE_RIDGE_M 0.13f
#define INSIDE_M 0.05f /* so far behind the outer face of a wall is its inner one */
#define ROOM_LAMP_HALF_M 0.13f
#define CEILING_M (DOOR_UP_M + 0.38f) /* or as high as the roof lets it */
#define LIT_SHARE 0.85f /* of the windows, in the evening */

static Vec3 on_wall(const HouseLine *line, float along_m, float out_m, float up_m);
static void add_wall_face(Site3 *site, const HouseLine *line, Vec2 span, Vec2 up, FaceStuff stuff);
static void add_wall(Site3 *site, const House *house, HouseWall wall);
static void add_post(Site3 *site, const HouseLine *line, float along_m, float top_m);
static void add_rail(Site3 *site, const HouseLine *line, Vec2 span, Vec2 up);
static void add_bay(Site3 *site, const HouseLine *line, int32_t bay, const House *house);
static bool add_paper(Site3 *site, const HouseLine *line, Vec2 span, const House *house);
static VillageFace *add_inside(Site3 *site, const HouseLine *line, Vec2 span, Vec2 up,
                               FaceStuff stuff, float glow);
static void add_room(Site3 *site, const House *house);
static void add_veranda(Site3 *site, const House *house);
static void add_steps(Site3 *site, const HouseParts *parts);
static void add_flat_stone(Site3 *site, float x, float y);
static void add_stores(Site3 *site, const House *house, const HouseParts *parts);
static void add_barrel(Site3 *site, Vec2 at, Vec2 half_and_tall_m);
static void add_roof(Site3 *site, const House *house);
static void add_slope(Site3 *site, const House *house, bool is_front);
static void add_end(Site3 *site, const House *house, float side);
static void add_ridge(Site3 *site, const House *house, float half_long_m, float top_m);
static void add_ridge_timbers(Site3 *site, float half, float top_m);
static void add_gable_window(Site3 *site, const House *house, float side);

void house_add_faces(VillageLook *look, const House *house, const Terrain *terrain) {
    Site3 site = { .look = look,
                   .terrain = terrain,
                   .plot = house->walls,
                   .base_m = house->floor_m,
                   .seed = house->seed };
    add_roof(&site, house); /* first: what it hides is not painted */
    for (int32_t wall = 0; wall < WALL_COUNT; wall++) {
        add_wall(&site, house, (HouseWall)wall);
    }
    if (house->veranda_m > 0) {
        add_veranda(&site, house);
    }
    const HouseParts parts = house_parts(house, terrain);
    add_steps(&site, &parts);
    add_stores(&site, house, &parts);
    if (house->kind != HOUSE_STORE) {
        add_room(&site, house);
    }
}

static Vec3 on_wall(const HouseLine *line, float along_m, float out_m, float up_m) {
    const Vec2 at = vec2_add(
        line->left, vec2_add(vec2_scale(line->along, along_m), vec2_scale(line->out, out_m)));
    return (Vec3){ at.x, at.y, up_m };
}

/* span: from where to where along the wall; up: from below to above */
static void add_wall_face(Site3 *site, const HouseLine *line, Vec2 span, Vec2 up, FaceStuff stuff) {
    add_face(site,
             (Vec3[4]){ on_wall(line, span.x, 0, up.y), on_wall(line, span.y, 0, up.y),
                        on_wall(line, span.x, 0, up.x), on_wall(line, span.y, 0, up.x) },
             stuff);
}

static void add_wall(Site3 *site, const House *house, HouseWall wall) {
    const HouseLine line = house_line(house, wall);
    const float long_m = line.bay_m * (float)line.bays;
    const float top_m = house->wall_top_m - house->floor_m,
                low_m = house->ground_m - house->floor_m;
    const bool is_store = house->kind == HOUSE_STORE;
    for (int32_t i = 0; i < line.bays; i++) {
        const Vec2 span = { line.bay_m * (float)i, line.bay_m * (float)(i + 1) };
        add_face(site,
                 (Vec3[4]){ on_wall(&line, span.x, -0.25f, 0), on_wall(&line, span.y, -0.25f, 0),
                            on_wall(&line, span.x, -0.25f, low_m - 0.1f),
                            on_wall(&line, span.y, -0.25f, low_m - 0.1f) },
                 is_store ? FACE_STONE : FACE_DARK);
        switch ((BayKind)house->bay[wall][i]) {
        case BAY_PLASTER:
            add_wall_face(site, &line, span, (Vec2){ 0, BOARDS_UP_M }, FACE_BOARDS);
            add_wall_face(site, &line, span, (Vec2){ BOARDS_UP_M, top_m }, FACE_PLASTER);
            break;
        case BAY_BOARDS: add_wall_face(site, &line, span, (Vec2){ 0, top_m }, FACE_BOARDS); break;
        case BAY_PAPER:
        case BAY_DOOR: add_bay(site, &line, i, house); break;
        }
    }
    add_rail(site, &line, (Vec2){ 0, long_m }, (Vec2){ -SILL_M, 0.02f });
    add_rail(site, &line, (Vec2){ 0, long_m }, (Vec2){ top_m - 0.16f, top_m });
    if (!is_store) {
        add_rail(site, &line, (Vec2){ 0, long_m }, (Vec2){ DOOR_UP_M, DOOR_UP_M + RAIL_M });
    }
    for (int32_t i = 0; i < line.bays; i++) { /* the last corner is the first of the next wall */
        if (!is_store || i == 0) {
            add_post(site, &line, line.bay_m * (float)i, top_m);
        }
    }
}

/* on its stone, however far below the floor the ground is there */
static void add_post(Site3 *site, const HouseLine *line, float along_m, float top_m) {
    const Vec3 at = on_wall(line, along_m, 0, 0);
    const float ground = ground_at(site, at.x, at.y), half = POST_HALF_M + POST_OUT_M;
    const float stone = STONE_HALF_M * (0.85f + 0.4f * any_of(site));
    add_box(site, (Vec3){ at.x - stone, at.y - stone, ground - 0.25f },
            (Vec3){ at.x + stone, at.y + stone, ground + STONE_UP_M }, FACE_STONE);
    add_box(site, (Vec3){ at.x - half, at.y - half, ground + STONE_UP_M },
            (Vec3){ at.x + half, at.y + half, top_m }, FACE_WOOD);
}

/* its front and its top: more of it is not seen */
static void add_rail(Site3 *site, const HouseLine *line, Vec2 span, Vec2 up) {
    const float out = 0.07f;
    add_face(site,
             (Vec3[4]){ on_wall(line, span.x, out, up.y), on_wall(line, span.y, out, up.y),
                        on_wall(line, span.x, out, up.x), on_wall(line, span.y, out, up.x) },
             FACE_WOOD);
    add_face(site,
             (Vec3[4]){ on_wall(line, span.x, 0, up.y), on_wall(line, span.y, 0, up.y),
                        on_wall(line, span.x, out, up.y), on_wall(line, span.y, out, up.y) },
             FACE_WOOD);
}

static void add_bay(Site3 *site, const HouseLine *line, int32_t bay, const House *house) {
    const Vec2 span = { line->bay_m * (float)bay, line->bay_m * (float)(bay + 1) };
    const float middle = 0.5f * (span.x + span.y), top_m = house->wall_top_m - house->floor_m;
    add_wall_face(site, line, span, (Vec2){ DOOR_UP_M, top_m }, FACE_PLASTER);
    if (house->bay[WALL_FRONT][bay] == BAY_DOOR && line->out.y < 0) {
        add_wall_face(site, line, (Vec2){ span.x, middle }, (Vec2){ 0, DOOR_UP_M }, FACE_DOOR);
        add_wall_face(site, line, (Vec2){ middle, span.y }, (Vec2){ 0, DOOR_UP_M }, FACE_DOOR);
    } else {
        const bool left_glows = add_paper(site, line, (Vec2){ span.x, middle }, house);
        const bool right_glows = add_paper(site, line, (Vec2){ middle, span.y }, house);
        if ((left_glows || right_glows) && site->look->lamp_count < VILLAGE_LAMPS_MAX &&
            (bay & 1) == 0) {
            const Vec3 at = on_wall(line, middle, 0.75f, 1.0f);
            const Vec2 xy = plot_to_world(&site->plot, (Vec2){ at.x, at.y });
            site->look->lamps[site->look->lamp_count++] =
                (Vec4){ xy.x - site->look->at.x, xy.y - site->look->at.y,
                        at.z + site->base_m - site->look->at.z, 0.5f };
        }
    }
    add_box(site, on_wall(line, middle - 0.03f, 0.0f, 0),
            on_wall(line, middle + 0.03f, 0.03f, DOOR_UP_M), FACE_WOOD);
}

/* one sliding door: a frame, a low board, and paper on a lattice; says whether light is behind it
 */
static bool add_paper(Site3 *site, const HouseLine *line, Vec2 span, const House *house) {
    const float glow = any_of(site) < LIT_SHARE ? 0.75f + 0.25f * any_of(site) : 0;
    add_wall_face(site, line, span, (Vec2){ 0, HOUSE_LOW_BOARD_M }, FACE_BOARDS);
    const VillageFace *sheet = add_face_lit(site,
                 (Vec3[4]){ on_wall(line, span.x, 0, DOOR_UP_M),
                            on_wall(line, span.y, 0, DOOR_UP_M), on_wall(line, span.x, 0, HOUSE_LOW_BOARD_M),
                            on_wall(line, span.y, 0, HOUSE_LOW_BOARD_M) },
                 FACE_PAPER, glow);
    if (house->kind != HOUSE_STORE) {
        VillageFace *inner = add_inside(site, line, span, (Vec2){ HOUSE_LOW_BOARD_M, DOOR_UP_M },
                                        FACE_PAPER, glow);
        if (sheet && inner) {
            inner->seed = sheet->seed; /* the same letters on both sides */
        }
        (void)add_inside(site, line, span, (Vec2){ 0, HOUSE_LOW_BOARD_M }, FACE_BOARDS, 0);
    }
    return glow > 0;
}

/* a part of a wall as one sees it from the room */
static VillageFace *add_inside(Site3 *site, const HouseLine *line, Vec2 span, Vec2 up,
                               FaceStuff stuff, float glow) {
    return add_face_lit(site,
                 (Vec3[4]){ on_wall(line, span.y, -INSIDE_M, up.y),
                            on_wall(line, span.x, -INSIDE_M, up.y),
                            on_wall(line, span.y, -INSIDE_M, up.x),
                            on_wall(line, span.x, -INSIDE_M, up.x) },
                 stuff, glow);
}

/* What is seen through a cut: one room with a floor of boards, a ceiling, a chest at the back and
 * a paper lamp on a cord. The paper doors have their inner side from add_paper. */
static void add_room(Site3 *site, const House *house) {
    const Vec2 half = house->walls.half_m;
    const float top_m = house->wall_top_m - house->floor_m;
    for (int32_t wall = 0; wall < WALL_COUNT; wall++) {
        const HouseLine line = house_line(house, (HouseWall)wall);
        for (int32_t i = 0; i < line.bays; i++) {
            const Vec2 span = { line.bay_m * (float)i, line.bay_m * (float)(i + 1) };
            const bool is_paper = house->bay[wall][i] == BAY_PAPER;
            (void)add_inside(site, &line, span, (Vec2){ is_paper ? DOOR_UP_M : 0, top_m }, FACE_PLASTER,
                       0);
        }
    }
    const Vec2 in = { half.x - INSIDE_M, half.y - INSIDE_M };
    const float up_m = clampf(top_m - house->eave_out_m * house->roof_rise, DOOR_UP_M + 0.04f,
                              CEILING_M);
    add_face(site,
             (Vec3[4]){ { -in.x, in.y, 0.01f }, { in.x, in.y, 0.01f }, { -in.x, -in.y, 0.01f },
                        { in.x, -in.y, 0.01f } },
             FACE_BOARDS);
    add_face(site,
             (Vec3[4]){ { -in.x, -in.y, up_m }, { in.x, -in.y, up_m },
                        { -in.x, in.y, up_m }, { in.x, in.y, up_m } },
             FACE_BOARDS);
    const Vec3 lamp = house_lamp_m(house);
    add_box(site, (Vec3){ lamp.x - 0.9f, in.y - 0.5f, 0 }, (Vec3){ lamp.x + 0.5f, in.y, 0.85f },
            FACE_BOARDS);
    const float r = ROOM_LAMP_HALF_M;
    for (int32_t i = 0; i < 4; i++) {
        static const Vec2 RING[5] = { { -1, -1 }, { 1, -1 }, { 1, 1 }, { -1, 1 }, { -1, -1 } };
        const Vec2 a = RING[i], b = RING[i + 1];
        add_face_lit(site,
                     (Vec3[4]){ { lamp.x + r * a.x, lamp.y + r * a.y, lamp.z + 1.5f * r },
                                { lamp.x + r * b.x, lamp.y + r * b.y, lamp.z + 1.5f * r },
                                { lamp.x + r * a.x, lamp.y + r * a.y, lamp.z - 1.5f * r },
                                { lamp.x + r * b.x, lamp.y + r * b.y, lamp.z - 1.5f * r } },
                     FACE_LANTERN, 1);
    }
}

static void add_veranda(Site3 *site, const House *house) {
    const float half = house->walls.half_m.x, wall = -house->walls.half_m.y;
    const float edge = wall - house->veranda_m;
    const float top_m = house->wall_top_m - house->floor_m;
    add_box(site, (Vec3){ -half, edge, -DECK_THICK_M }, (Vec3){ half, wall, 0 }, FACE_BOARDS);
    const int32_t posts = house->bays_x;
    for (int32_t i = 0; i <= posts; i++) {
        const float x = lerpf(-half + 0.1f, half - 0.1f, (float)i / (float)posts), y = edge + 0.12f;
        const float ground = ground_at(site, x, y), h = POST_HALF_M;
        const bool carries_eaves = house->kind == HOUSE_LARGE && i % 2 == 0;
        add_box(site, (Vec3){ x - 0.15f, y - 0.15f, ground - 0.25f },
                (Vec3){ x + 0.15f, y + 0.15f, ground + 0.10f }, FACE_STONE);
        add_box(site, (Vec3){ x - h, y - h, ground + 0.10f },
                (Vec3){ x + h, y + h, carries_eaves ? top_m - 0.45f : -DECK_THICK_M }, FACE_WOOD);
    }
}

/* flat stones before the door, up from the ground */
static void add_steps(Site3 *site, const HouseParts *parts) {
    const Vec2 from = parts->steps_from_m;
    const float ground = ground_at(site, from.x, from.y - 0.4f);
    for (int32_t i = 0; i < parts->step_count; i++) {
        const float top = -HOUSE_STEP_UP_M * (float)(i + 1);
        const float y = from.y - HOUSE_STEP_DEEP_M * (float)(i + 1);
        add_box(site, (Vec3){ from.x - HOUSE_STEP_HALF_M, y, ground - 0.3f },
                (Vec3){ from.x + HOUSE_STEP_HALF_M, y + 0.40f, top }, FACE_STONE);
    }
    for (int32_t i = 0; i < 3; i++) { /* and a few to walk on */
        const float out = HOUSE_STEP_DEEP_M * (float)parts->step_count + 0.60f + 0.82f * (float)i;
        add_flat_stone(site, from.x + 0.35f * (any_of(site) - 0.5f), from.y - out);
    }
}

/* its upper side, and the same a little lower: from the camera that is seen as its thickness */
static void add_flat_stone(Site3 *site, float x, float y) {
    const float wide = 0.40f + 0.10f * any_of(site), deep = wide * (0.68f + 0.12f * any_of(site));
    const float up = ground_at(site, x, y);
    for (int32_t i = 1; i <= FLAT_STONE_LAYERS; i++) {
        const float z = up + FLAT_STONE_UP_M * (float)i / FLAT_STONE_LAYERS;
        VillageFace *face = add_face_lit(site,
                                         (Vec3[4]){ { x - wide, y + deep, z },
                                                    { x + wide, y + deep, z },
                                                    { x - wide, y - deep, z },
                                                    { x + wide, y - deep, z } },
                                         FACE_STEP, i == FLAT_STONE_LAYERS ? 1 : 0);
        if (face) {
            face->seed = site->seed; /* one stone, one shape */
        }
    }
}

/* firewood under the eaves of one end, barrels beside the door */
static void add_stores(Site3 *site, const House *house, const HouseParts *parts) {
    if (parts->has_wood) {
        const Vec2 low = parts->wood_low, high = parts->wood_high;
        const float ground = ground_at(site, low.x, 0.5f * (low.y + high.y));
        add_box(site, (Vec3){ low.x, low.y, ground - 0.3f },
                (Vec3){ high.x, high.y, parts->wood_top_m - house->floor_m }, FACE_LOGS);
    }
    for (int32_t i = 0; i < parts->barrel_count; i++) {
        add_barrel(site, parts->barrels[i],
                   (Vec2){ parts->barrel_half_m[i], parts->barrel_tall_m[i] });
    }
}

/* staves and three hoops */
static void add_barrel(Site3 *site, Vec2 at, Vec2 half_and_tall_m) {
    const float x = at.x, y = at.y, ground = ground_at(site, x, y);
    const float wide = half_and_tall_m.x, tall = half_and_tall_m.y;
    add_pole(site, (Vec3){ x, y, ground - 0.2f }, (Vec3){ x, y, ground + tall },
             (Vec2){ wide * 0.86f, wide }, FACE_BOARDS);
    for (int32_t i = 0; i < 2; i++) {
        const float up = ground + tall * (0.22f + 0.55f * (float)i);
        add_pole(site, (Vec3){ x, y, up }, (Vec3){ x, y, up + 0.07f },
                 (Vec2){ wide + 0.012f, wide + 0.014f }, FACE_CANE);
    }
    add_face(site,
             (Vec3[4]){ { x - 0.7f * wide, y + 0.7f * wide, ground + tall - 0.02f },
                        { x + 0.7f * wide, y + 0.7f * wide, ground + tall - 0.02f },
                        { x - 0.7f * wide, y - 0.7f * wide, ground + tall - 0.02f },
                        { x + 0.7f * wide, y - 0.7f * wide, ground + tall - 0.02f } },
             FACE_WOOD);
}

static void add_roof(Site3 *site, const House *house) {
    const float deep = house->walls.half_m.y + house->eave_out_m;
    const float half_long = house->walls.half_m.x + house->eave_out_m;
    const float eave_m = house->wall_top_m - house->floor_m + house->roof_thick_m -
                         house->eave_out_m * house->roof_rise;
    add_slope(site, house, true);
    add_slope(site, house, false);
    add_end(site, house, -1);
    add_end(site, house, 1);
    add_ridge(site, house, half_long - house->gable_in_m, eave_m + deep * house->roof_rise);
    /* what one sees from below, and what keeps the light of the sky out */
    const float under = eave_m - house->roof_thick_m;
    add_face(site,
             (Vec3[4]){ { -half_long + 0.1f, deep - 0.1f, under + 0.05f },
                        { half_long - 0.1f, deep - 0.1f, under + 0.05f },
                        { -half_long + 0.1f, -deep + 0.1f, under + 0.05f },
                        { half_long - 0.1f, -deep + 0.1f, under + 0.05f } },
             FACE_DARK);
    if (house->has_smoke && site->look->smoke_count < VILLAGE_SMOKES_MAX) {
        const float x = (house->door ? 1 : -1) * 0.7f * (half_long - house->gable_in_m);
        const Vec2 xy = plot_to_world(&site->plot, (Vec2){ x, 0 });
        site->look->smokes[site->look->smoke_count++] =
            (Vec4){ xy.x - site->look->at.x, xy.y - site->look->at.y,
                    eave_m + deep * house->roof_rise + 0.25f + site->base_m - site->look->at.z,
                    any_of(site) };
    }
}

/* the front or the back: up to gable_in_m it gets shorter with the ends, from there it does not;
 * below it the cut edge */
static void add_slope(Site3 *site, const House *house, bool is_front) {
    const float deep = house->walls.half_m.y + house->eave_out_m;
    const float half_long = house->walls.half_m.x + house->eave_out_m;
    const float eave_m = house->wall_top_m - house->floor_m + house->roof_thick_m -
                         house->eave_out_m * house->roof_rise;
    const float turn = is_front ? 1 : -1, in = fminf(house->gable_in_m, deep);
    const FaceStuff stuff = house->kind == HOUSE_STORE ? FACE_TILE : FACE_THATCH;
    const float top_x = half_long - in, out = in > 0 && in < deep ? 0.30f : 0; /* over the gable */
    const Vec3 below[2] = { { -half_long, -deep, eave_m }, { half_long, -deep, eave_m } };
    const Vec3 middle[2] = { { -top_x, -deep + in, eave_m + in * house->roof_rise },
                             { top_x, -deep + in, eave_m + in * house->roof_rise } };
    const Vec3 above[2] = { { -top_x - out, 0, eave_m + deep * house->roof_rise },
                            { top_x + out, 0, eave_m + deep * house->roof_rise } };
    const Vec3 thick = { 0, 0.12f, -house->roof_thick_m };
#define TURNED(p) ((Vec3){ turn * (p).x, turn * (p).y, (p).z })
    if (in > 0) {
        add_face(
            site,
            (Vec3[4]){ TURNED(middle[0]), TURNED(middle[1]), TURNED(below[0]), TURNED(below[1]) },
            stuff);
    }
    if (in < deep) {
        const Vec3 left = { middle[0].x - out, middle[0].y, middle[0].z };
        const Vec3 right = { middle[1].x + out, middle[1].y, middle[1].z };
        add_face(site, (Vec3[4]){ TURNED(above[0]), TURNED(above[1]), TURNED(left), TURNED(right) },
                 stuff);
    }
    const Vec3 under[2] = { vec3_add(below[0], thick), vec3_add(below[1], thick) };
    add_face(site,
             (Vec3[4]){ TURNED(below[0]), TURNED(below[1]), TURNED(under[0]), TURNED(under[1]) },
             house->kind == HOUSE_STORE ? FACE_WOOD : FACE_THATCH_END);
#undef TURNED
}

/* the sloping end below, and the upright gable over it */
static void add_end(Site3 *site, const House *house, float side) {
    const float deep = house->walls.half_m.y + house->eave_out_m;
    const float half_long = house->walls.half_m.x + house->eave_out_m;
    const float eave_m = house->wall_top_m - house->floor_m + house->roof_thick_m -
                         house->eave_out_m * house->roof_rise;
    const float in = fminf(house->gable_in_m, deep), rise = house->roof_rise;
    const float x = side * half_long, top_x = side * (half_long - in);
    const float level = eave_m + in * rise, top = eave_m + deep * rise;
    if (in > 0) {
        const float cut = side * 0.12f;
        add_face(site,
                 (Vec3[4]){ { top_x, side * -(deep - in), level },
                            { top_x, side * (deep - in), level },
                            { x, side * -deep, eave_m },
                            { x, side * deep, eave_m } },
                 FACE_THATCH);
        add_face(site,
                 (Vec3[4]){ { x, side * -deep, eave_m },
                            { x, side * deep, eave_m },
                            { x - cut, side * -deep, eave_m - house->roof_thick_m },
                            { x - cut, side * deep, eave_m - house->roof_thick_m } },
                 FACE_THATCH_END);
    }
    if (in < deep && in > 0) {
        const float w = deep - in;
        add_face(site,
                 (Vec3[4]){ { top_x, side * -0.01f, top - 0.1f },
                            { top_x, side * 0.01f, top - 0.1f },
                            { top_x, side * -w, level },
                            { top_x, side * w, level } },
                 FACE_BOARDS);
    }
    if (in <= 0) {
        add_gable_window(site, house, side);
    }
}

/* the gable of a storehouse is its wall, up to the tiles, with a small barred window */
static void add_gable_window(Site3 *site, const House *house, float side) {
    const float wall_x = side * house->walls.half_m.x, w = house->walls.half_m.y;
    const float wall_top = house->wall_top_m - house->floor_m;
    const float top = wall_top + w * house->roof_rise;
    const float x = wall_x + side * 0.02f, half = 0.36f, up = wall_top - 0.55f;
    add_face(site,
             (Vec3[4]){ { wall_x, side * -0.01f, top },
                        { wall_x, side * 0.01f, top },
                        { wall_x, side * -w, wall_top },
                        { wall_x, side * w, wall_top } },
             FACE_PLASTER);
    add_face(site,
             (Vec3[4]){ { x, side * -half, up + 0.75f },
                        { x, side * half, up + 0.75f },
                        { x, side * -half, up },
                        { x, side * half, up } },
             FACE_DOOR);
    const float eave_x = side * (house->walls.half_m.x + house->eave_out_m);
    const float deep = w + house->eave_out_m;
    const float low = wall_top + house->roof_thick_m - house->eave_out_m * house->roof_rise;
    for (int32_t i = -1; i <= 1; i += 2) { /* the boards along its edge */
        add_beam(site, (Vec3){ eave_x, (float)i * deep, low - 0.06f },
                 (Vec3){ eave_x, 0, low + deep * house->roof_rise - 0.06f }, 0.07f, FACE_WOOD);
    }
}

/* Thatch: a thick roll of bark and straw, held down by crossed timbers. Tiles: a low wall of them.
 */
static void add_ridge(Site3 *site, const House *house, float half_long_m, float top_m) {
    if (house->kind == HOUSE_STORE) {
        add_box(site, (Vec3){ -half_long_m, -0.12f, top_m - 0.1f },
                (Vec3){ half_long_m, 0.12f, top_m + TILE_RIDGE_M }, FACE_BUNDLE);
        return;
    }
    const float half = fmaxf(half_long_m, 0.3f) + 0.42f;
    static const Vec2 ROLL[5] = {
        { -0.62f, -0.42f }, { -0.36f, 0.06f }, { 0, 0.22f }, { 0.36f, 0.06f }, { 0.62f, -0.42f }
    };
    for (int32_t i = 0; i < 4; i++) {
        const Vec2 a = ROLL[i], b = ROLL[i + 1];
        const Vec3 low[2] = { { -half, a.x, top_m + a.y }, { half, a.x, top_m + a.y } };
        const Vec3 high[2] = { { -half, b.x, top_m + b.y }, { half, b.x, top_m + b.y } };
        if (i < 2) {
            add_face(site, (Vec3[4]){ high[0], high[1], low[0], low[1] }, FACE_BUNDLE);
        } else {
            add_face(site, (Vec3[4]){ low[1], low[0], high[1], high[0] }, FACE_BUNDLE);
        }
    }
    for (int32_t end = -1; end <= 1; end += 2) {
        const float x = (float)end * half, s = (float)end;
        add_face(site,
                 (Vec3[4]){ { x, s * -0.36f, top_m + 0.1f },
                            { x, s * 0.36f, top_m + 0.1f },
                            { x, s * -0.62f, top_m - 0.42f },
                            { x, s * 0.62f, top_m - 0.42f } },
                 FACE_THATCH_END);
    }
    add_ridge_timbers(site, half, top_m);
    add_beam(site, (Vec3){ -half - 0.12f, 0, top_m + 0.30f },
             (Vec3){ half + 0.12f, 0, top_m + 0.30f }, 0.075f, FACE_WOOD);
}

/* crossed pairs over the roll of straw */
static void add_ridge_timbers(Site3 *site, float half, float top_m) {
    const int32_t pairs = 1 + (int32_t)roundf(2 * (half - 0.3f) / CROSS_EVERY_M);
    for (int32_t i = 0; i < pairs; i++) {
        const float x =
            lerpf(-half + 0.3f, half - 0.3f, pairs > 1 ? (float)i / (float)(pairs - 1) : 0.5f);
        for (int32_t s = -1; s <= 1; s += 2) {
            const float y = (float)s;
            add_beam(site, (Vec3){ x + 0.05f * y, y * 0.92f, top_m - 0.62f },
                     (Vec3){ x + 0.05f * y, y * -0.34f, top_m + 0.62f }, 0.062f, FACE_WOOD);
        }
    }
}
