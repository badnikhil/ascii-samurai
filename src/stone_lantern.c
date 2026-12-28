#include "stone_lantern.h"

#include <math.h>

#include "village_faces.h"
#include "village_jars.h"

#define PARTS 4
#define CAP 3
#define CRACKS_NS 60.0f /* TASTE: kg m/s at one corner; 50 kg from half a metre have 155 */
#define BESIDE_KNOB_M 0.02f

/* the solids of add_stone_lantern in village_jars.c, counted from 1, by the part they belong to */
static const uint8_t STONE_PART[] = { 0, 0, 1, 2, 2, CAP, CAP };
static const float PART_TOP_M[PARTS] = { 0.16f, 0.62f, 0.95f, 1.30f };

static int32_t part_of(const VillageFace *face) {
    const size_t solid = face->solid;
    return solid > 0 && solid < sizeof STONE_PART ? STONE_PART[solid] : 2; /* the windows */
}

void stone_lantern_loosen(Wood *wood, const WoodAround *around, int32_t prop, Vec3 push_ns,
                          float up_m) {
    const int32_t number = wood_take_prop(wood, around, prop);
    const WoodPiece whole = wood->pieces[number];
    wood_take_blocks(&wood->pieces[number], around->colliders);
    for (int32_t part = 0; part < PARTS; part++) {
        WoodPiece *piece =
            part == 0 ? &wood->pieces[number] : wood_next_place(wood, around->colliders);
        *piece = (WoodPiece){ .prop = prop,
                              .timber = { 0, STONE_KG_PER_M3, 0.2f },
                              .is_stone = true,
                              .at = whole.foot,
                              .foot = whole.foot,
                              .axes = whole.axes };
        for (int32_t i = 0; i < whole.face_count; i++) {
            if (part_of(&whole.faces[i].face) == part) {
                FacePart *face = &piece->faces[piece->face_count++];
                *face = whole.faces[i];
                for (int32_t k = 0; k < 4; k++) { /* back from the middle of the whole to its foot */
                    face->face.corner[k] =
                        vec3_add(face->face.corner[k], wood_to_piece(piece, whole.at));
                }
            }
        }
        wood_weigh(piece);
        piece->was_at = piece->at;
        piece->was_axes = piece->axes;
        const float foot_m = part == 0 ? 0 : PART_TOP_M[part - 1];
        if (up_m >= foot_m && (up_m < PART_TOP_M[part] || part == CAP)) {
            const Vec3 at = { piece->at.x, piece->at.y, whole.foot.z + up_m };
            wood_push(piece, push_ns, vec3_cross(vec3_sub(at, piece->at), push_ns));
        }
    }
    wood->props_cut[prop] = true;
}

/* through the middle of its underside and beside the place of the blow */
static int32_t split_cap(const WoodPiece *from, WoodPiece *out) {
    const Vec3 to_blow = { from->snaps_at.x, from->snaps_at.y, 0 };
    const Vec3 way = vec3_len(to_blow) > BESIDE_KNOB_M ? vec3_norm(to_blow) : (Vec3){ 1, 0, 0 };
    const Vec3 across = { -way.y, way.x, 0 };
    /* it cracks where stone carved to a knob is thinnest: beside that, which stays whole */
    const Plane plane = { across, 0.09f };
    Vec3 reached[8];
    for (int32_t i = 0; i < 8; i++) {
        const float off_m = 0.1f * ((float)(i % 4) - 1.5f);
        reached[i] = vec3_add(vec3_scale(way, off_m), vec3_scale(across, plane.off_m));
        reached[i].z = i < 4 ? -0.05f : 0.08f;
    }
    return wood_split(from, &(WoodPlane){ plane, reached, 8 }, out, PARTS);
}

void stone_lantern_crack(Wood *wood, const WoodAround *around) {
    static WoodPiece halves[PARTS]; /* too large for the stack */
    for (int32_t i = 0; i < wood_count(wood); i++) {
        WoodPiece *piece = &wood->pieces[i];
        const bool is_cap = piece->is_stone && piece->board_count == 2 && !piece->is_cracked &&
                            piece->corner_count > 0 && piece->told_ns > CRACKS_NS &&
                            piece->quiet_steps == 0 && part_of(&piece->faces[0].face) == CAP;
        if (!is_cap) {
            continue;
        }
        piece->is_cracked = true;
        const WoodPiece from = *piece;
        const int32_t count = split_cap(&from, halves);
        for (int32_t k = 0; k < count && count > 1; k++) {
            halves[k].is_stone = halves[k].is_cracked = true;
            halves[k].was_at = halves[k].at;
            halves[k].was_axes = halves[k].axes;
            halves[k].foot = from.foot;
            halves[k].vel_mps = from.vel_mps;
            *(k == 0 ? piece : wood_next_place(wood, around->colliders)) = halves[k];
        }
    }
}
