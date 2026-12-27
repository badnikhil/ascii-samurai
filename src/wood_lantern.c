#include "wood_lantern.h"

#include <math.h>

#define SQUASHED_M 0.45f /* TASTE: what is higher over the ground keeps its form */
#define PRESSED_LEAST_M 0.004f

typedef struct { /* along the axes of the piece */
    Vec3 up;
    float lowest_m, deep_m;
} Pressed;

static Vec3 pressed(const Pressed *by, Vec3 at);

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
