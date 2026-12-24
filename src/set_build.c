#include "set_build.h"

#include <math.h>
#include <string.h>

#include "hash.h"

#define FIRST_GLYPH ' '
#define ROUND_MAX 24

static Vec3 face_at(const SetFace *face, Vec2 at_m);
static char pick(const SetWeave *weave, uint32_t seed, float *out_tone);
static void add_letter(LookSet *set, const MeshLetter *letter);

SetFace set_face_south(float west, float y, float top) {
    return (SetFace){ { west, y, top }, { 1, 0, 0 }, { 0, 0, -1 } };
}

SetFace set_face_west(float x, float north, float top) {
    return (SetFace){ { x, north, top }, { 0, -1, 0 }, { 0, 0, -1 } };
}

SetFace set_face_up(float west, float north, float z) {
    return (SetFace){ { west, north, z }, { 1, 0, 0 }, { 0, -1, 0 } };
}

static Vec3 face_at(const SetFace *face, Vec2 at_m) {
    return vec3_add(face->at,
                    vec3_add(vec3_scale(face->right, at_m.x), vec3_scale(face->down, at_m.y)));
}

static void add_letter(LookSet *set, const MeshLetter *letter) {
    if (set->mesh.letter_count == set->mesh.letter_max) {
        set->mesh.left_out++;
        return;
    }
    set->mesh.letters[set->mesh.letter_count++] = *letter;
}

void set_sign(LookSet *set, const SetFace *face, const SetSign *sign) {
    if (sign->glyph == ' ') {
        return;
    }
    add_letter(set, &(MeshLetter){
                        .pos = face_at(face, sign->at_m),
                        .normal = vec3_cross(face->down, face->right),
                        .grain = face->down,
                        .half_m = vec2_scale(sign->cell_m, 0.5f),
                        .place = { (float)(sign->glyph - FIRST_GLYPH), sign->tone },
                        .stuff = sign->stuff,
                    });
}

void set_body(LookSet *set, const SetFace *face, Vec2 size_m, uint8_t stuff) {
    const Vec3 corners[4] = { face->at, face_at(face, (Vec2){ size_m.x, 0 }),
                              face_at(face, (Vec2){ 0, size_m.y }), face_at(face, size_m) };
    mesh_add_net(&set->mesh, &(MeshNet){ corners, 2, 2, false, stuff, MESH_KEPT });
}

static char pick(const SetWeave *weave, uint32_t seed, float *out_tone) {
    const uint32_t by = hash_u32(seed);
    *out_tone = weave->tone * (1 + weave->uneven * (2 * hash_unit(1, 0, by) - 1));
    return weave->signs[by % (uint32_t)strlen(weave->signs)];
}

void set_signs(LookSet *set, const SetFace *face, Vec2 size_m, const SetWeave *weave) {
    const int32_t cols = (int32_t)fmaxf(roundf(size_m.x / weave->cell_m.x), 1);
    const int32_t rows = (int32_t)fmaxf(roundf(size_m.y / weave->cell_m.y), 1);
    const Vec2 cell_m = { size_m.x / (float)cols, size_m.y / (float)rows };
    const uint32_t seed = (uint32_t)set->mesh.letter_count;
    for (int32_t row = 0; row < rows; row++) {
        for (int32_t col = 0; col < cols; col++) {
            SetSign sign = { { ((float)col + 0.5f) * cell_m.x, ((float)row + 0.5f) * cell_m.y },
                             cell_m,
                             weave->stuff,
                             ' ',
                             0 };
            sign.glyph = pick(weave, hash2_u32(col, row, seed), &sign.tone);
            set_sign(set, face, &sign);
        }
    }
}

void set_cover(LookSet *set, const SetFace *face, Vec2 size_m, const SetWeave *weave) {
    set_body(set, face, size_m, weave->stuff);
    set_signs(set, face, size_m, weave);
}

void set_box(LookSet *set, Vec3 low, Vec3 high, const SetWeave *sides, const SetWeave *top) {
    const Vec3 size = vec3_sub(high, low);
    const SetFace south = set_face_south(low.x, low.y, high.z);
    const SetFace west = set_face_west(low.x, high.y, high.z);
    const SetFace up = set_face_up(low.x, high.y, high.z);
    set_cover(set, &south, (Vec2){ size.x, size.z }, sides);
    set_cover(set, &west, (Vec2){ size.y, size.z }, sides);
    set_cover(set, &up, (Vec2){ size.x, size.y }, top);
}

void set_net(LookSet *set, const Vec3 *points, int32_t cols, int32_t rows, bool closed,
             const SetWeave *weave) {
    SolidMesh *mesh = &set->mesh;
    const int32_t first = mesh->letter_count;
    const MeshNet net = { points, cols,         rows,
                          closed, weave->stuff, MESH_KEPT + (uint32_t)mesh->letter_count };
    mesh_add_net(mesh, &net);
    mesh_add_letters(mesh, &net, weave->cell_m);
    int32_t kept = first;
    for (int32_t i = first; i < mesh->letter_count; i++) {
        MeshLetter letter = mesh->letters[i];
        const char glyph = pick(weave, letter.seed, &letter.place.y);
        letter.place.x = (float)(glyph - FIRST_GLYPH);
        if (glyph != ' ') {
            mesh->letters[kept++] = letter;
        }
    }
    mesh->letter_count = kept;
}

void set_turned(LookSet *set, Vec3 foot, const Vec2 *profile, int32_t rows, int32_t cols,
                const SetWeave *weave) {
    MeshRing rings[MESH_RINGS_MAX];
    Vec3 points[MESH_RINGS_MAX * ROUND_MAX];
    for (int32_t i = 0; i < rows; i++) {
        const Vec3 middle = { foot.x, foot.y, foot.z + profile[i].y };
        rings[i] = (MeshRing){ middle, { profile[i].x, 0, 0 }, { 0, profile[i].x, 0 } };
    }
    mesh_net_round(rings, rows, cols, points);
    set_net(set, points, cols, rows, true, weave);
}

void set_lamp(LookSet *set, Vec3 at, float strength) {
    if (set->lamp_count < LOOK_LAMPS) {
        set->lamps[set->lamp_count++] = (Vec4){ at.x, at.y, at.z, strength };
    }
}
