#include "wood_lantern.h"

#include <math.h>

#define SQUASHED_M 0.45f /* TASTE: what is higher over the ground keeps its form */
#define PRESSED_LEAST_M 0.004f
#define ARM_FROM_M 0.02f      /* what is so far beside the post is its arm, */
#define ARM_PARTS_MAX 4
#define BREAKS_BESIDE_M 0.01f /* and there it breaks */

typedef struct { /* along the axes of the piece */
    Vec3 up;
    float lowest_m, deep_m;
} Pressed;

static Vec3 pressed(const Pressed *by, Vec3 at);
static int32_t break_arm(const WoodPiece *from, WoodPiece *out);

/* ponytail: its weight and its sides (WoodSide) stay those of the whole lantern */
void wood_lantern_press(WoodPiece *piece, Vec3 origin, const Terrain *terrain) {
    float deepest_m = 0;
    for (int32_t i = 0; i < piece->corner_count; i++) {
        const Vec3 p = vec3_add(origin, wood_from_piece(piece, piece->corners[i]));
        deepest_m = fmaxf(deepest_m, terrain_height(terrain, p.x, p.y) - p.z);
    }
    if (deepest_m < PRESSED_LEAST_M) {
        return;
    }
    const Vec3 up = wood_along_piece(piece, (Vec3){ 0, 0, 1 });
    float lowest_m = INFINITY;
    for (int32_t i = 0; i < piece->corner_count; i++) {
        lowest_m = fminf(lowest_m, vec3_dot(up, piece->corners[i]));
    }
    const Pressed by = { up, lowest_m, deepest_m };
    for (int32_t i = 0; i < piece->corner_count; i++) {
        piece->corners[i] = pressed(&by, piece->corners[i]);
    }
    for (int32_t i = 0; i < piece->edge_count; i++) {
        piece->edges[i] = pressed(&by, piece->edges[i]);
    }
    for (int32_t i = 0; i < piece->face_count; i++) {
        for (int32_t k = 0; k < 4; k++) {
            Vec3 *corner = &piece->faces[i].face.corner[k];
            *corner = pressed(&by, *corner);
        }
    }
}

static Vec3 pressed(const Pressed *by, Vec3 at) {
    const float over_m = vec3_dot(by->up, at) - by->lowest_m;
    const float share = clampf(1 - over_m / SQUASHED_M, 0, 1);
    return vec3_add(at, vec3_scale(by->up, share * by->deep_m));
}

void wood_lantern_tear(WoodPiece *piece) {
    for (int32_t i = 0; i < piece->face_count; i++) {
        VillageFace *face = &piece->faces[i].face;
        if (face->stuff == FACE_LANTERN) {
            face->stuff = FACE_TORN;
        }
    }
}

/* The wind moves only lanterns under eaves (look_lamps.c); here the air is still */
void wood_lantern_swing(WoodPiece *piece) {
    const float cord_m = VILLAGE_LANTERN_CORD_M + 0.5f * VILLAGE_LANTERN_TALL_M;
    if (piece->is_fast && piece->has_flame) {
        lantern_swing_step(&piece->swing, (Vec2){ 0, 0 }, cord_m);
    }
}

Vec3 wood_lantern_hook(const WoodPiece *piece) {
    const Vec3 from_foot = { VILLAGE_POST_ARM_M, 0, VILLAGE_POST_HOOK_M };
    return vec3_add(piece->foot, body_axes_vector(&piece->axes, from_foot));
}

void wood_lantern_break_arms(Wood *wood, const WoodAround *around) {
    for (int32_t i = 0; i < wood_count(wood); i++) {
        WoodPiece *piece = &wood->pieces[i];
        const bool snaps = piece->snaps;
        piece->snaps = false;
        if (!snaps || piece->prop == WOOD_NO_PROP ||
            around->village->props[piece->prop].what != &VILLAGE_LANTERN_POST) {
            continue;
        }
        const WoodPiece from = *piece;
        WoodPiece parts[ARM_PARTS_MAX];
        const int32_t count = break_arm(&from, parts);
        for (int32_t k = 0; k < count && count > 1; k++) {
            parts[k].was_at = parts[k].at;
            parts[k].was_axes = parts[k].axes;
            parts[k].vel_mps = from.vel_mps;
            *(k == 0 ? piece : wood_next_place(wood, around->colliders)) = parts[k];
        }
    }
}

/* returns how many pieces it leaves; less than two: it was not hit on the arm */
static int32_t break_arm(const WoodPiece *from, WoodPiece *out) {
    WoodBoard post = { 0 }; /* the beam that her blade went through */
    for (int32_t b = 0; b < from->board_count; b++) {
        for (int32_t i = from->boards[b].first; i < from->boards[b].end; i++) {
            post = from->sides[i].is_fresh ? from->boards[b] : post;
        }
    }
    const Vec3 hit = from->snaps_at;
    for (int32_t i = post.first; i < post.end; i++) {
        const WoodSide *side = &from->sides[i];
        const bool is_upright = fabsf(side->plane.out.z) < 0.1f;
        if (is_upright && plane_over(&side->plane, hit) > ARM_FROM_M) {
            const float back_m = plane_over(&side->plane, hit) - BREAKS_BESIDE_M;
            const Vec3 beside = vec3_sub(hit, vec3_scale(side->plane.out, back_m));
            const Plane plane = { side->plane.out, side->plane.off_m + BREAKS_BESIDE_M };
            return wood_split(from, &(WoodPlane){ plane, &beside, 1, 0 }, out, ARM_PARTS_MAX);
        }
    }
    return 0;
}
