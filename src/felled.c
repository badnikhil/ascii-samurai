#include "felled.h"

#define GREEN_KG_M3 900.0f
#define LEAVES_KG_M2 0.35f
#define TWIGS_HOLD_M 0.30f
#define ON_CUT_M 0.01f
#define FORKS_FROM 0.6f /* of the height where the crown begins: no bough leaves the trunk lower */

static int32_t nearest_bough(const Felled *felled, Vec3 at);

void felled_begin(Felled *out, const Tree *tree, int32_t number, const TreeForm *form) {
    *out = (Felled){ .is_there = true, .number = number };
    for (int32_t i = 0; i < form->wood_count && out->trunk_count < FELLED_TRUNK_MAX; i++) {
        if (tree_wood_is_trunk(&form->wood[i])) {
            out->trunk[out->trunk_count++] = form->wood[i];
        }
    }
    int32_t large = 0;
    for (int32_t i = 0; i < form->cloud_count; i++) {
        large += !form->clouds[i].on_rim;
    }
    const int32_t every = 1 + large / FELLED_BOUGHS_MAX;
    for (int32_t i = 0, nth = 0; i < form->cloud_count; i++) {
        const TreeCloud *cloud = &form->clouds[i];
        if (!cloud->on_rim && nth++ % every == 0) {
            out->boughs[out->bough_count++] = (FelledBough){
                .at = cloud->middle, .root = felled_root(tree, cloud), .half_m = cloud->half_m,
                .holds_m = TWIGS_HOLD_M
            };
        }
    }
    for (int32_t i = 0; i < out->bough_count; i++) {
        out->boughs[i].leaves_m2 = tree_crown_m2(tree) / (float)out->bough_count;
        out->boughs[i].kg = LEAVES_KG_M2 * out->boughs[i].leaves_m2;
    }
    for (int32_t i = 0; i < form->wood_count && out->bough_count > 0; i++) {
        const TreeWood *wood = &form->wood[i];
        const float r = 0.5f * (wood->from_m + wood->to_m);
        if (!tree_wood_is_trunk(wood)) {
            out->boughs[nearest_bough(out, vec3_lerp(wood->from, wood->to, 0.5f))].kg +=
                GREEN_KG_M3 * PI_F * r * r * vec3_len(vec3_sub(wood->to, wood->from));
        }
    }
}

static int32_t nearest_bough(const Felled *felled, Vec3 at) {
    int32_t nearest = 0;
    float nearest_m = INFINITY;
    for (int32_t i = 0; i < felled->bough_count; i++) {
        const float far_m = vec3_len(vec3_sub(felled->boughs[i].at, at));
        if (far_m < nearest_m) {
            nearest_m = far_m;
            nearest = i;
        }
    }
    return nearest;
}

void felled_part(Felled *out, const Felled *from, const Plane *cut, float side) {
    *out = *from;
    out->bough_count = 0;
    for (int32_t i = 0; i < from->bough_count; i++) {
        if (side * plane_over(cut, from->boughs[i].root) >= 0) {
            out->boughs[out->bough_count++] = from->boughs[i];
        }
    }
    if (out->cut_count < FELLED_CUTS_MAX) {
        const float off_m = cut->off_m - vec3_dot(cut->out, from->foot);
        out->cuts[out->cut_count++] = (Plane){ vec3_scale(cut->out, -side), -side * off_m };
    }
    out->trunk_count = 0;
    out->notch_j = 0;
    for (int32_t i = 0; i < from->trunk_count; i++) {
        TreeWood left = from->trunk[i];
        Vec3 slant;
        if (felled_clip(out, &left, &slant)) {
            out->trunk[out->trunk_count++] = left;
        }
    }
}

void felled_move_middle(Felled *felled, Vec3 middle) {
    felled->foot = vec3_sub(felled->foot, middle);
    for (int32_t i = 0; i < felled->bough_count; i++) {
        felled->boughs[i].at = vec3_sub(felled->boughs[i].at, middle);
        felled->boughs[i].root = vec3_sub(felled->boughs[i].root, middle);
    }
}

Vec3 felled_root(const Tree *tree, const TreeCloud *cloud) {
    return (Vec3){ cloud->middle.x - cloud->out.x * tree->crown_m,
                   cloud->middle.y - cloud->out.y * tree->crown_m,
                   fmaxf(cloud->middle.z, FORKS_FROM * tree->crown_base_m) };
}

bool felled_is_last_cut(const Felled *felled, Vec3 at) {
    if (felled->cut_count == 0) { /* no tree */
        return true;
    }
    const Plane *last = &felled->cuts[felled->cut_count - 1];
    return fabsf(plane_over(last, vec3_sub(at, felled->foot))) < ON_CUT_M;
}

bool felled_has(const Felled *felled, Vec3 root) {
    bool has = true;
    for (int32_t i = 0; i < felled->cut_count; i++) {
        has = has && plane_over(&felled->cuts[i], root) <= 0;
    }
    return has;
}

/* ponytail: a piece of trunk that is cut twice shows only the last cut aslant */
bool felled_clip(const Felled *felled, TreeWood *trunk, Vec3 *out_slant) {
    *out_slant = (Vec3){ 0, 0, 0 };
    for (int32_t i = 0; i < felled->cut_count; i++) {
        const Plane *cut = &felled->cuts[i];
        float from_m = plane_over(cut, trunk->from), to_m = plane_over(cut, trunk->to);
        if (from_m > 0 && to_m > 0) {
            return false;
        }
        if (from_m <= 0 && to_m <= 0) {
            continue;
        }
        if (to_m > 0) {
            *trunk = (TreeWood){ .from = trunk->to, .to = trunk->from, .from_m = trunk->to_m,
                                 .to_m = trunk->from_m, .seed = trunk->seed };
            from_m = to_m;
            to_m = plane_over(cut, trunk->to);
        }
        const float share = from_m / (from_m - to_m);
        trunk->from = vec3_lerp(trunk->from, trunk->to, share);
        trunk->from_m = lerpf(trunk->from_m, trunk->to_m, share);
        const Vec3 along = vec3_norm(vec3_sub(trunk->to, trunk->from));
        *out_slant = vec3_scale(cut->out, -1 / vec3_dot(cut->out, along));
    }
    return true;
}
