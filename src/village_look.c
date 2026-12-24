#include "village_look.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "hash.h"
#include "village_faces.h"

/* The camera of the 3D view never turns: letters are counted so that from there they look as wide
 * and as high as they should, also on what stands aslant. */
#define LOOK_YAW_RAD (PI_F / 3)
#define LOOK_DOWN_RAD 0.838f
#define LEAST_FORESHORTENED 0.42f
#define LAMP_FAR_M 26.0f /* a lamp this far from the middle of the picture is outside of it */
#define LAMP_FADES_M 5.0f

static Vec2 letter_m(FaceStuff stuff);
static uint16_t count_of(float long_m, Vec3 along, float letter);

void village_look_collect(VillageLook *look, const Village *village, const Terrain *terrain) {
    const bool is_known = look->made_from == village && look->middle_m.x == village->middle_m.x &&
                          look->middle_m.y == village->middle_m.y;
    if (is_known) {
        return;
    }
    look->made_from = village;
    look->middle_m = village->middle_m;
    look->face_count = look->lamp_count = look->smoke_count = look->left_out = look->cut_count = 0;
    look->made++;
    if (!village->is_there) {
        return;
    }
    if (!look->faces) {
        look->faces = malloc(VILLAGE_FACES_MAX * sizeof *look->faces);
    }
    if (!look->faces) {
        fprintf(stderr, "village: no memory to draw it\n");
        return;
    }
    const Vec2 middle = village->middle_m;
    look->at = (Vec3){ middle.x, middle.y, terrain_height(terrain, middle.x, middle.y) };
    for (int32_t i = 0; i < village->house_count; i++) {
        house_add_faces(look, &village->houses[i], terrain);
    }
    yard_add_faces(look, village, terrain);
    memmove(&look->faces[look->face_count - look->cut_count],
            &look->faces[VILLAGE_FACES_MAX - look->cut_count],
            (size_t)look->cut_count * sizeof *look->faces);
}

void village_look_free(VillageLook *look) {
    free(look->faces);
    *look = (VillageLook){ 0 };
}

int32_t village_look_lamps(const VillageLook *look, Vec3 near_m, Vec4 *out_world, int32_t max) {
    const Vec3 from = vec3_sub(near_m, look->at);
    float out_m = LAMP_FAR_M; /* where the nearest one stands that is left out */
    float far_m[VILLAGE_LAMPS_MAX];
    int32_t count = 0;
    for (int32_t i = 0; i < look->lamp_count; i++) {
        const Vec4 lamp = look->lamps[i];
        const float far = hypotf(lamp.x - from.x, lamp.y - from.y);
        if (far > LAMP_FAR_M) {
            continue;
        }
        if (count == max) {
            out_m = fminf(out_m, max > 0 ? fmaxf(far, far_m[max - 1]) : far);
        }
        int32_t at = count < max ? count++ : max; /* kept in order, the farthest falls out */
        while (at > 0 && far_m[at - 1] > far) {
            if (at < max) {
                far_m[at] = far_m[at - 1];
                out_world[at] = out_world[at - 1];
            }
            at--;
        }
        if (at < max) {
            far_m[at] = far;
            out_world[at] =
                (Vec4){ lamp.x + look->at.x, lamp.y + look->at.y, lamp.z + look->at.z, lamp.w };
        }
    }
    for (int32_t i = 0; i < count; i++) {
        out_world[i].w *= clampf((out_m - far_m[i]) / LAMP_FADES_M, 0, 1);
    }
    return count;
}

void add_face(Site3 *site, const Vec3 corners[4], FaceStuff stuff) {
    add_face_lit(site, corners, stuff, 0);
}

VillageFace *add_face_lit(Site3 *site, const Vec3 corners[4], FaceStuff stuff, float glow) {
    VillageLook *look = site->look;
    if (look->face_count == VILLAGE_FACES_MAX) {
        look->left_out++;
        return NULL;
    }
    const bool is_cut = stuff == FACE_LEAF || stuff == FACE_WHITE || stuff == FACE_STEP;
    look->face_count++; /* the cut ones gather at the far end and come down when all are there */
    look->cut_count += is_cut;
    VillageFace *face = &look->faces[is_cut ? VILLAGE_FACES_MAX - look->cut_count
                                            : look->face_count - look->cut_count - 1];
    *face = (VillageFace){ .stuff = (uint8_t)stuff,
                           .glow = (uint8_t)(255 * glow),
                           .seed = hash2_u32(look->face_count, 1, site->seed) };
    for (int32_t i = 0; i < 4; i++) {
        const Vec2 at = plot_to_world(&site->plot, (Vec2){ corners[i].x, corners[i].y });
        face->corner[i] = (Vec3){ at.x - look->at.x, at.y - look->at.y,
                                  corners[i].z + site->base_m - look->at.z };
    }
    const Vec3 *c = face->corner;
    const Vec3 above = vec3_sub(c[1], c[0]), below = vec3_sub(c[3], c[2]);
    const Vec3 across = vec3_add(above, below);
    const Vec3 unit = vec3_norm(across);
    const Vec3 fall = vec3_scale(vec3_add(vec3_sub(c[2], c[0]), vec3_sub(c[3], c[1])), 0.5f);
    const Vec3 down = vec3_sub(fall, vec3_scale(unit, vec3_dot(fall, unit)));
    const Vec2 letter = letter_m(stuff);
    face->cols = count_of(fmaxf(vec3_len(above), vec3_len(below)), unit, letter.x);
    face->rows = count_of(vec3_len(down), vec3_norm(down), letter.y);
    return face;
}

/* at the usual distance: 9 x 16 points of a picture of 1080 rows */
static Vec2 letter_m(FaceStuff stuff) {
    switch (stuff) {
    case FACE_THATCH: return (Vec2){ 0.060f, 0.115f };
    case FACE_THATCH_END: return (Vec2){ 0.062f, 0.105f };
    case FACE_PAPER: return (Vec2){ 0.066f, 0.105f };
    case FACE_SOIL: return (Vec2){ 0.080f, 0.130f };
    case FACE_LEAF:
    case FACE_WHITE: return (Vec2){ 9, 9 }; /* one */
    case FACE_FISH: return (Vec2){ 0.075f, 0.11f };
    case FACE_BOARDS:
    case FACE_DOOR: return (Vec2){ 0.068f, 0.095f };
    case FACE_STEP: return (Vec2){ 0.075f, 0.090f };
    case FACE_LOGS: return (Vec2){ 0.115f, 0.115f };
    case FACE_TILE: return (Vec2){ 0.150f, 0.165f }; /* a letter is a tile */
    default: return (Vec2){ 0.060f, 0.100f };
    }
}

static uint16_t count_of(float long_m, Vec3 along, float letter) {
    const Vec3 ahead = { cosf(LOOK_YAW_RAD) * cosf(LOOK_DOWN_RAD),
                         sinf(LOOK_YAW_RAD) * cosf(LOOK_DOWN_RAD), -sinf(LOOK_DOWN_RAD) };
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

void add_beam(Site3 *site, Vec3 from, Vec3 to, float half_m, FaceStuff stuff) {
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

void add_pole(Site3 *site, Vec3 foot, Vec3 top, Vec2 radius_m, FaceStuff stuff) {
    enum { SIDES = 8 };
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
    const float turn = LOOK_YAW_RAD - 0.5f * PI_F - site->plot.turn_rad;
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
