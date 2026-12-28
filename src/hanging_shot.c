#include "hanging_shot.h"

#include "hanging_cut.h"
#include "triangle.h"

#define TUGS_MPS 5.0f /* TASTE: what the shaft and its feathers draw along, of the nodes round it */

typedef struct {
    Vec3 from, by; /* from the origin of the cloth */
} Shot;

/* the place in this cell of nodes, 0..1 each way */
static bool meets_cell(const Cloth *cloth, const ClothPiece *piece, const Shot *shot, int32_t node,
                       Vec2 *out) {
    const Vec3 a = cloth->pos[node], b = cloth->pos[node + 1];
    const Vec3 c = cloth->pos[node + piece->cols], d = cloth->pos[node + piece->cols + 1];
    if (triangle_crossed(shot->from, shot->by, (Vec3[3]){ a, b, c }, out)) {
        return true;
    }
    if (triangle_crossed(shot->from, shot->by, (Vec3[3]){ d, c, b }, out)) {
        *out = (Vec2){ 1 - out->x, 1 - out->y };
        return true;
    }
    return false;
}

static void tear(HungCloth *hung, int32_t number, Vec2 at, Vec3 way, bool burns) {
    Cloth *cloth = &hung->cloth;
    const ClothPiece *piece = &cloth->pieces[number];
    const int32_t col = (int32_t)at.x, row = (int32_t)at.y;
    for (int32_t i = 0; i < 4; i++) {
        const int32_t node = piece->first + col + i % 2 + (row + i / 2) * piece->cols;
        if (cloth->lightness[node] > 0) {
            cloth->vel_mps[node] = vec3_add(cloth->vel_mps[node], vec3_scale(way, TUGS_MPS));
        }
    }
    const Vec2 share = { at.x / (float)(piece->cols - 1), at.y / (float)(piece->rows - 1) };
    const bool is_side = hanging_lies_on_side(hung);
    hung->holes[hung->shots++ % HUNG_HOLES] =
        hanging_cloth_place(hung, number, is_side ? (Vec2){ share.y, share.x } : share);
    if (burns) {
        const int32_t thread = (int32_t)roundf(is_side ? at.y : at.x);
        hung->parts[number].burns[thread] = hung->parts[number].is_charred[thread] = true;
        hung->burns = true;
    }
}

void hanging_shot(HungCloth *hung, Vec3 from, Vec3 to, bool burns) {
    const Shot shot = { vec3_sub(from, hung->origin), vec3_sub(to, from) };
    for (int32_t i = 0; i < hung->cloth.piece_count; i++) {
        const ClothPiece *piece = &hung->cloth.pieces[i];
        for (int32_t k = 0; k < (piece->cols - 1) * (piece->rows - 1); k++) {
            const int32_t col = k % (piece->cols - 1), row = k / (piece->cols - 1);
            Vec2 at;
            const int32_t node = piece->first + col + row * piece->cols;
            if (meets_cell(&hung->cloth, piece, &shot, node, &at)) {
                tear(hung, i, vec2_add(at, (Vec2){ (float)col, (float)row }),
                     vec3_norm(shot.by), burns);
                return;
            }
        }
    }
}
