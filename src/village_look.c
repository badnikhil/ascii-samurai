#include "village_look.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "hash.h"
#include "village_faces.h"

/* The camera of the 3D view never turns: letters are counted so that from there they look as wide
 * and as high as they should, also on what stands aslant. */
#define SEEN_YAW_RAD (PI_F / 3)
#define SEEN_DOWN_RAD 0.838f
#define LEAST_FORESHORTENED 0.42f
#define DOOR_ROOM_M 0.02f
#define DOOR_THICK_M 0.08f
#define LIES_FLAT 0.7f /* of a board: how much of the way out of it goes up or down */

static Vec2 letter_m(FaceStuff stuff);
static uint16_t count_of(float long_m, Vec3 along, float letter);
static void tie_paper_to_lamps(VillageLook *look, int32_t first_face, int32_t first_lamp);
static void take_out(VillageLook *look, int32_t first, int32_t end);
static bool copy_houses(VillageLook *look);
static void add_long(Site3 *site, Vec3 from, Vec3 to, float half_m, FaceStuff stuff);

void village_look_collect(VillageLook *look, const Village *village, const Terrain *terrain) {
    const bool is_known = look->made_from == village && look->middle_m.x == village->middle_m.x &&
                          look->middle_m.y == village->middle_m.y;
    if (is_known) {
        return;
    }
    look->made_from = village;
    look->middle_m = village->middle_m;
    look->face_count = look->lamp_count = look->smoke_count = look->left_out = look->cut_count = 0;
    memset(look->props_gone, 0, sizeof look->props_gone);
    memset(look->houses_gone, 0, sizeof look->houses_gone);
    memset(look->is_on_post, 0, sizeof look->is_on_post);
    memset(look->lamps_moved_m, 0, sizeof look->lamps_moved_m);
    look->part_count = look->house_part_count = look->screens.hidden = 0;
    look->made++;
    look->changes++;
    if (!village->is_there) {
        return;
    }
    if (!look->faces) {
        look->faces = malloc(VILLAGE_FACES_MAX * sizeof *look->faces);
    }
    if (!look->faces || !village_look_make_parts(look)) {
        fprintf(stderr, "village: no memory to draw it\n");
        return;
    }
    look->room = VILLAGE_FACES_MAX;
    const Vec2 middle = village->middle_m;
    look->at = (Vec3){ middle.x, middle.y, terrain_height(terrain, middle.x, middle.y) };
    for (int32_t i = 0; i < village->house_count; i++) {
        const int32_t first_face = look->face_count - look->cut_count;
        const int32_t first_lamp = look->lamp_count;
        house_add_faces(look, &village->houses[i], terrain);
        tie_paper_to_lamps(look, first_face, first_lamp);
        look->house_faces[i] = first_face;
        look->house_faces[i + 1] = look->face_count - look->cut_count;
    }
    if (!copy_houses(look)) {
        fprintf(stderr, "village: no memory for houses that burn\n");
    }
    const int32_t first_face = look->face_count - look->cut_count, first_lamp = look->lamp_count;
    yard_add_faces(look, village, terrain);
    tie_paper_to_lamps(look, first_face, first_lamp);
    memmove(&look->faces[look->face_count - look->cut_count],
            &look->faces[look->room - look->cut_count],
            (size_t)look->cut_count * sizeof *look->faces);
}

/* Lit paper belongs to the nearest lamp of its own house or yard; only every other bay has one. */
static void tie_paper_to_lamps(VillageLook *look, int32_t first_face, int32_t first_lamp) {
    for (int32_t i = first_face; i < look->face_count - look->cut_count; i++) {
        VillageFace *face = &look->faces[i];
        if ((face->stuff != FACE_PAPER && face->stuff != FACE_LANTERN) || face->glow == 0) {
            continue;
        }
        const Vec3 middle = vec3_lerp(face->corner[0], face->corner[3], 0.5f);
        float nearest_m = INFINITY;
        for (int32_t lamp = first_lamp; lamp < look->lamp_count; lamp++) {
            const Vec4 at = look->lamps[lamp];
            const float far_m = vec3_len(vec3_sub((Vec3){ at.x, at.y, at.z }, middle));
            if (far_m < nearest_m) {
                nearest_m = far_m;
                face->lamp = (uint8_t)(lamp + 1);
            }
        }
    }
}

bool village_look_make_parts(VillageLook *look) {
    if (!look->parts) {
        look->parts = malloc(VILLAGE_PARTS_MAX * sizeof *look->parts);
    }
    return look->parts != NULL;
}

void village_look_hide_props(VillageLook *look, const bool gone[VILLAGE_PROPS_MAX]) {
    for (int32_t i = 0; i < VILLAGE_PROPS_MAX; i++) {
        if (gone[i] && !look->props_gone[i]) {
            look->props_gone[i] = true;
            take_out(look, look->prop_faces[i], look->prop_faces[i + 1]);
        }
    }
}

void village_look_hide_house(VillageLook *look, int32_t house, const Plot *walls) {
    if (look->houses_gone[house]) {
        return;
    }
    look->houses_gone[house] = true;
    take_out(look, look->house_faces[house], look->house_faces[house + 1]);
    for (int32_t i = look->smoke_count - 1; i >= 0; i--) {
        const Vec2 at = { look->at.x + look->smokes[i].x, look->at.y + look->smokes[i].y };
        if (plot_gap(walls, at) < 0) {
            look->smokes[i] = look->smokes[--look->smoke_count];
        }
    }
}

VillageFace village_look_hide_door(VillageLook *look, const Screen *door) {
    const Vec3 from = vec3_sub(door->corner, look->at), along = door->along;
    const int32_t house = door->place.house;
    VillageFace sheet = { .glow = UINT8_MAX };
    for (int32_t f = look->house_faces[house]; f < look->house_faces[house + 1]; f++) {
        const VillageFace *face = &look->faces[f];
        bool is_of_it = face->stuff == FACE_PAPER || face->stuff == FACE_BOARDS ||
                        face->stuff == FACE_DOOR;
        for (int32_t i = 0; i < 4 && is_of_it; i++) {
            const Vec3 off = vec3_sub(face->corner[i], from);
            const float across = vec3_dot(off, along);
            const Vec3 beside = vec3_sub((Vec3){ off.x, off.y, 0 }, vec3_scale(along, across));
            is_of_it = across > -DOOR_ROOM_M && across < door->wide_m + DOOR_ROOM_M &&
                       vec3_len(beside) < DOOR_THICK_M && off.z < DOOR_ROOM_M &&
                       off.z > -HOUSE_DOOR_UP_M - DOOR_ROOM_M;
        }
        if (is_of_it) {
            const bool is_outside = vec3_dot(vec3_sub(face->corner[1], face->corner[0]), along) > 0;
            sheet = face->stuff == FACE_PAPER && is_outside ? *face : sheet;
            take_out(look, f, f + 1);
            if (look->of_houses) { /* nor when the house burns */
                memset(look->of_houses[f].corner, 0, sizeof look->of_houses[f].corner);
            }
        }
    }
    return sheet;
}

static void take_out(VillageLook *look, int32_t first, int32_t end) {
    for (int32_t f = first; f < end; f++) {
        memset(look->faces[f].corner, 0, sizeof look->faces[f].corner);
    }
    look->changes++;
}

/* they are the first of all faces; false: no memory */
static bool copy_houses(VillageLook *look) {
    const size_t bytes = (size_t)(look->face_count - look->cut_count) * sizeof *look->faces;
    free(look->of_houses);
    look->of_houses = malloc(bytes);
    if (look->of_houses) {
        memcpy(look->of_houses, look->faces, bytes);
    }
    return look->of_houses != NULL;
}

void village_look_free(VillageLook *look) {
    free(look->faces);
    free(look->of_houses);
    free(look->parts);
    *look = (VillageLook){ 0 };
}

void add_face(Site3 *site, const Vec3 corners[4], FaceStuff stuff) {
    add_face_lit(site, corners, stuff, 0);
}

VillageFace *add_face_lit(Site3 *site, const Vec3 corners[4], FaceStuff stuff, float glow) {
    VillageLook *look = site->look;
    if (look->face_count == look->room) {
        look->left_out++;
        return NULL;
    }
    const bool is_cut = stuff == FACE_LEAF || stuff == FACE_WHITE || stuff == FACE_STEP;
    look->face_count++; /* the cut ones gather at the far end and come down when all are there */
    look->cut_count += is_cut;
    VillageFace *face = &look->faces[is_cut ? look->room - look->cut_count
                                            : look->face_count - look->cut_count - 1];
    *face = (VillageFace){ .stuff = (uint8_t)stuff,
                           .glow = (uint8_t)(255 * glow),
                           .solid = site->solid,
                           .seed = hash2_u32(look->face_count - site->first_face, 1, site->seed) };
    for (int32_t i = 0; i < 4; i++) {
        const Vec2 at = plot_to_world(&site->plot, (Vec2){ corners[i].x, corners[i].y });
        face->corner[i] = (Vec3){ at.x - look->at.x, at.y - look->at.y,
                                  corners[i].z + site->base_m - look->at.z };
    }
    const Vec3 *c = face->corner;
    const Vec3 out = vec3_norm(vec3_cross(vec3_sub(c[2], c[0]), vec3_sub(c[1], c[0])));
    if (stuff == FACE_BOARDS && fabsf(out.z) > LIES_FLAT) {
        face->glow = UINT8_MAX;
    }
    face_count_letters(face);
    return face;
}

void face_count_letters(VillageFace *face) {
    const Vec3 *c = face->corner;
    const Vec3 above = vec3_sub(c[1], c[0]), below = vec3_sub(c[3], c[2]);
    const Vec3 across = vec3_add(above, below);
    const Vec3 unit = vec3_norm(across);
    const Vec3 fall = vec3_scale(vec3_add(vec3_sub(c[2], c[0]), vec3_sub(c[3], c[1])), 0.5f);
    const Vec3 down = vec3_sub(fall, vec3_scale(unit, vec3_dot(fall, unit)));
    const Vec2 letter = letter_m((FaceStuff)face->stuff);
    face->cols = count_of(fmaxf(vec3_len(above), vec3_len(below)), unit, letter.x);
    face->rows = count_of(vec3_len(down), vec3_norm(down), letter.y);
}

/* at the usual distance: 9 x 16 points of a picture of 1080 rows */
static Vec2 letter_m(FaceStuff stuff) {
    switch (stuff) {
    case FACE_THATCH: return (Vec2){ 0.060f, 0.115f };
    case FACE_THATCH_END: return (Vec2){ 0.062f, 0.105f };
    case FACE_SHOJI:
    case FACE_SHOJI_BACK:
    case FACE_FLAP:
    case FACE_PAPER: return (Vec2){ 0.066f, 0.105f };
    case FACE_SOIL: return (Vec2){ 0.080f, 0.130f };
    case FACE_LEAF:
    case FACE_WHITE: return (Vec2){ 9, 9 }; /* one */
    case FACE_FISH: return (Vec2){ 0.075f, 0.11f };
    case FACE_BOARDS:
    case FACE_DOOR: return (Vec2){ 0.068f, 0.095f };
    case FACE_STEP: return (Vec2){ 0.075f, 0.090f };
    case FACE_LOGS: return (Vec2){ 0.115f, 0.115f };
    case FACE_RINGS: return (Vec2){ 0.026f, 0.042f };
    case FACE_FRESH: return (Vec2){ 0.040f, 0.055f }; /* the edge of a board is thin */
    case FACE_CLAY: return (Vec2){ 0.036f, 0.050f }; /* a shard is no broader than a hand */
    case FACE_GRAIN: return (Vec2){ 0.022f, 0.027f };
    case FACE_BRONZE: return (Vec2){ 0.034f, 0.050f };
    case FACE_TILE: return (Vec2){ 0.150f, 0.165f }; /* a letter is a tile */
    default: return (Vec2){ 0.060f, 0.100f };
    }
}

static uint16_t count_of(float long_m, Vec3 along, float letter) {
    const Vec3 ahead = { cosf(SEEN_YAW_RAD) * cosf(SEEN_DOWN_RAD),
                         sinf(SEEN_YAW_RAD) * cosf(SEEN_DOWN_RAD), -sinf(SEEN_DOWN_RAD) };
    const float away = vec3_dot(along, ahead);
    const float seen = fmaxf(sqrtf(fmaxf(1 - away * away, 0)), LEAST_FORESHORTENED);
    return (uint16_t)clampf(roundf(long_m * seen / letter), 1, 60000);
}

void add_box(Site3 *site, Vec3 a_corner, Vec3 b_corner, FaceStuff stuff) {
    const Vec3 low = { fminf(a_corner.x, b_corner.x), fminf(a_corner.y, b_corner.y),
                       fminf(a_corner.z, b_corner.z) };
    const Vec3 high = { fmaxf(a_corner.x, b_corner.x), fmaxf(a_corner.y, b_corner.y),
                        fmaxf(a_corner.z, b_corner.z) };
    const Vec2 ring[5] = {
        { low.x, low.y }, { high.x, low.y }, { high.x, high.y }, { low.x, high.y }, { low.x, low.y }
    };
    for (int32_t i = 0; i < 4; i++) {
        const Vec2 a = ring[i], b = ring[i + 1];
        add_face(site,
                 (Vec3[4]){ { a.x, a.y, high.z },
                            { b.x, b.y, high.z },
                            { a.x, a.y, low.z },
                            { b.x, b.y, low.z } },
                 stuff);
    }
    add_face(site,
             (Vec3[4]){ { low.x, high.y, high.z },
                        { high.x, high.y, high.z },
                        { low.x, low.y, high.z },
                        { high.x, low.y, high.z } },
             stuff);
}

void add_board(Site3 *site, const Vec3 corners[4], float thick_m, FaceStuff stuff) {
    const Vec3 out = vec3_norm(
        vec3_cross(vec3_sub(corners[2], corners[0]), vec3_sub(corners[1], corners[0])));
    Vec3 back[4];
    for (int32_t i = 0; i < 4; i++) {
        back[i] = vec3_sub(corners[i], vec3_scale(out, thick_m));
    }
    static const int32_t ROUND[5] = { 2, 3, 1, 0, 2 };
    site->solid = ++site->solids;
    add_face(site, corners, stuff);
    add_face(site, (Vec3[4]){ back[2], back[3], back[0], back[1] }, stuff);
    for (int32_t i = 0; i < 4; i++) {
        const int32_t a = ROUND[i], b = ROUND[i + 1];
        add_face(site, (Vec3[4]){ corners[a], corners[b], back[a], back[b] }, stuff);
    }
    site->solid = 0;
}

void add_beam(Site3 *site, Vec3 from, Vec3 to, float half_m, FaceStuff stuff) {
    site->solid = ++site->solids;
    add_long(site, from, to, half_m, stuff);
    site->solid = 0;
}

void add_cord(Site3 *site, Vec3 from, Vec3 to, float half_m, FaceStuff stuff) {
    site->solid = SOLID_CORD;
    add_long(site, from, to, half_m, stuff);
    site->solid = 0;
}

static void add_long(Site3 *site, Vec3 from, Vec3 to, float half_m, FaceStuff stuff) {
    const Vec3 along = vec3_norm(vec3_sub(to, from));
    const Vec3 hint = fabsf(along.z) > 0.9f ? (Vec3){ 0, 1, 0 } : (Vec3){ 0, 0, 1 };
    const Vec3 side = vec3_scale(vec3_norm(vec3_cross(along, hint)), half_m);
    const Vec3 up = vec3_scale(vec3_norm(vec3_cross(side, along)), half_m);
    Vec3 ring[5];
    ring[0] = vec3_add(up, vec3_scale(side, -1));
    ring[1] = vec3_add(up, side);
    ring[2] = vec3_sub(side, up);
    ring[3] = vec3_sub(vec3_scale(side, -1), up);
    ring[4] = ring[0];
    for (int32_t i = 0; i < 4; i++) { /* rows run along the beam, so its letters stand in line */
        add_face(site,
                 (Vec3[4]){ vec3_add(from, ring[i]), vec3_add(to, ring[i]),
                            vec3_add(from, ring[i + 1]), vec3_add(to, ring[i + 1]) },
                 stuff);
    }
    add_face(site,
             (Vec3[4]){ vec3_add(to, ring[1]), vec3_add(to, ring[0]), vec3_add(to, ring[2]),
                        vec3_add(to, ring[3]) },
             stuff);
    add_face(site,
             (Vec3[4]){ vec3_add(from, ring[0]), vec3_add(from, ring[1]), vec3_add(from, ring[3]),
                        vec3_add(from, ring[2]) },
             stuff);
}

#define SIDES 8 /* of what is round */

/* corners of a circle about a place; they go round to the left as seen against `along` */
static void ring_about(Vec3 middle, Vec3 along, float radius_m, Vec3 out[SIDES]) {
    const Vec3 hint = fabsf(along.z) > 0.9f ? (Vec3){ 0, 1, 0 } : (Vec3){ 0, 0, 1 };
    const Vec3 side = vec3_norm(vec3_cross(hint, along)), up = vec3_cross(along, side);
    for (int32_t i = 0; i < SIDES; i++) {
        const float turn = TAU_F * (float)i / SIDES;
        out[i] = vec3_add(middle, vec3_add(vec3_scale(side, radius_m * cosf(turn)),
                                           vec3_scale(up, radius_m * sinf(turn))));
    }
}

void add_round_beam(Site3 *site, Vec3 foot, Vec3 top, Vec2 radius_m, FaceStuff stuff) {
    const Vec3 along = vec3_norm(vec3_sub(top, foot));
    Vec3 low[SIDES], high[SIDES];
    ring_about(foot, along, radius_m.x, low);
    ring_about(top, along, radius_m.y, high);
    site->solid = ++site->solids;
    for (int32_t i = 0; i < SIDES; i++) {
        const int32_t next = (i + 1) % SIDES;
        add_face(site, (Vec3[4]){ high[i], high[next], low[i], low[next] }, stuff);
    }
    for (int32_t i = 0; i < SIDES / 2 - 1; i++) { /* the ends, in strips across them */
        const int32_t a = (SIDES - i) % SIDES, b = i + 1, c = SIDES - 1 - i, d = i + 2;
        add_face(site, (Vec3[4]){ high[b], high[a], high[d], high[c] }, stuff);
        add_face(site, (Vec3[4]){ low[a], low[b], low[c], low[d] }, stuff);
    }
    site->solid = 0;
}

void add_pole(Site3 *site, Vec3 foot, Vec3 top, Vec2 radius_m, FaceStuff stuff) {
    for (int32_t i = 0; i < SIDES; i++) {
        const float a = TAU_F * (float)i / SIDES, b = TAU_F * (float)(i + 1) / SIDES;
        const Vec2 from = { cosf(a), sinf(a) }, to = { cosf(b), sinf(b) };
        const float low = radius_m.x, high = radius_m.y;
        add_face(site,
                 (Vec3[4]){ { top.x + high * from.x, top.y + high * from.y, top.z },
                            { top.x + high * to.x, top.y + high * to.y, top.z },
                            { foot.x + low * from.x, foot.y + low * from.y, foot.z },
                            { foot.x + low * to.x, foot.y + low * to.y, foot.z } },
                 stuff);
    }
}

void add_leaf(Site3 *site, Vec3 foot, Vec3 tip, float half_m, FaceStuff stuff) {
    /* broad side to the camera, which stands to the south-south-west */
    const float turn = SEEN_YAW_RAD - 0.5f * PI_F - site->plot.turn_rad;
    const Vec3 side = { half_m * cosf(turn), half_m * sinf(turn), 0 };
    add_face(site,
             (Vec3[4]){ vec3_sub(tip, side), vec3_add(tip, side), vec3_sub(foot, side),
                        vec3_add(foot, side) },
             stuff);
}

float ground_at(const Site3 *site, float x, float y) {
    const Vec2 at = plot_to_world(&site->plot, (Vec2){ x, y });
    return terrain_height(site->terrain, at.x, at.y) - site->base_m;
}

float any_of(Site3 *site) {
    site->seed = hash_u32(site->seed + 0x9e3779b9u);
    return unit_from_u32(site->seed);
}
