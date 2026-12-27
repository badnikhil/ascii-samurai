#include "look_wood.h"

#include "look_blow_flying.h"
#include "look_scene.h"
#include "rotation.h"

#define DUST_PER_NS 0.035f /* 30 kg m/s: as much as a man who falls */
#define DUST_PLACES 3      /* along the edge that lands */

static void add_piece(VillageLook *look, const WoodPiece *piece, Vec3 from, float alpha);

void look_wood_collect(VillageLook *look, const Wood *wood, float alpha) {
    look->part_count = 0;
    if (wood->made == 0) {
        return;
    }
    village_look_hide_props(look, wood->props_gone);
    for (int32_t i = 0; i < wood_count(wood); i++) {
        add_piece(look, &wood->pieces[i], vec3_sub(wood->origin, look->at), alpha);
    }
}

static void add_piece(VillageLook *look, const WoodPiece *piece, Vec3 from, float alpha) {
    const Vec3 at = vec3_add(from, vec3_lerp(piece->was_at, piece->at, alpha));
    const Vec3 foot = vec3_add(from, piece->foot);
    const BodyAxes axes =
        body_axes_from(vec3_lerp(piece->was_axes.left, piece->axes.left, alpha),
                       vec3_lerp(piece->was_axes.up, piece->axes.up, alpha));
    for (int32_t i = 0; i < piece->face_count && look->part_count < VILLAGE_PARTS_MAX; i++) {
        FacePart *part = &look->parts[look->part_count++];
        *part = piece->faces[i];
        for (int32_t k = 0; k < 4; k++) {
            const Vec3 stands = vec3_add(at, body_axes_vector(&axes, part->face.corner[k]));
            const Vec3 off = rotation_apply(piece->tilts, vec3_sub(stands, foot));
            part->face.corner[k] = vec3_add(foot, off);
        }
    }
}

void look_wood_add_dust(LookScene *look, const Wood *wood, float alpha) {
    for (int32_t i = 0; i < WOOD_KNOCKS; i++) {
        const WoodKnock *knock = &wood->knocks[i];
        for (int32_t k = 0; k < DUST_PLACES && knock->kind == WOOD_THUD; k++) {
            const float share = (float)k / (DUST_PLACES - 1);
            const BanditKnock lands = { .at = vec3_lerp(knock->at_m, knock->to_m, share),
                                        .hard = DUST_PER_NS * knock->hard,
                                        .steps = knock->steps };
            look_blow_add_dust(look, &lands, (uint32_t)(i * DUST_PLACES + k), alpha);
        }
    }
}
