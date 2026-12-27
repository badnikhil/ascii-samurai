#include "look_wood.h"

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
    const BodyAxes axes =
        body_axes_from(vec3_lerp(piece->was_axes.left, piece->axes.left, alpha),
                       vec3_lerp(piece->was_axes.up, piece->axes.up, alpha));
    for (int32_t i = 0; i < piece->face_count && look->part_count < VILLAGE_PARTS_MAX; i++) {
        FacePart *part = &look->parts[look->part_count++];
        *part = piece->faces[i];
        for (int32_t k = 0; k < 4; k++) {
            part->face.corner[k] = vec3_add(at, body_axes_vector(&axes, part->face.corner[k]));
        }
    }
}
