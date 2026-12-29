/* What is solid of a piece of wood for her while it does not move: upright blocks, each as high as
 * the piece is there. */
#include <math.h>

#include "wood.h"

#define BLOCK_M 0.37f    /* she steps onto nothing narrower: is_wide_enough in world.c */
#define LOOKS_IN_BLOCK 4 /* places each way, for the height of a block */
#define INTO_GROUND_M 0.3f
#define LETS_BLADE_J_PER_M2 0.1f

static float top_over(const WoodPiece *piece, Vec2 at);
static float top_round(const WoodPiece *piece, Vec2 middle);
static void place_corners(const WoodPiece *piece, int32_t face, Vec3 out[4]);
static bool is_over_block(const Vec3 c[4], Vec2 middle);
static float top_of_face(const Vec3 c[4], Vec2 at);

void wood_stand_blocks(const Wood *wood, WoodPiece *piece, const ColliderId *old, int32_t count,
                       Colliders *colliders) {
    for (int32_t i = 0; i < count; i++) {
        Shape block = colliders_get(colliders, old[i])->shape;
        block.z1 = wood->origin.z + top_over(piece, (Vec2){ block.at.x - wood->origin.x,
                                                            block.at.y - wood->origin.y });
        wood_add_block(piece, &block, colliders);
    }
}

/* The middle of block i of a row from low to high. None reaches out of the row, unless it is one
 * alone and too wide. */
static float block_middle(float low, float high, int32_t i, int32_t count) {
    const float first = low + 0.5f * BLOCK_M, last = high - 0.5f * BLOCK_M;
    return count > 1 ? lerpf(first, last, (float)i / (float)(count - 1)) : 0.5f * (low + high);
}

void wood_lay_blocks(const Wood *wood, WoodPiece *piece, const WoodAround *around) {
    Vec2 low = { INFINITY, INFINITY }, high = { -INFINITY, -INFINITY };
    for (int32_t i = 0; i < piece->corner_count; i++) {
        const Vec3 p = wood_from_piece(piece, piece->corners[i]);
        low = (Vec2){ fminf(low.x, p.x), fminf(low.y, p.y) };
        high = (Vec2){ fmaxf(high.x, p.x), fmaxf(high.y, p.y) };
    }
    const int32_t cols = (int32_t)ceilf((high.x - low.x) / BLOCK_M);
    const int32_t rows = (int32_t)ceilf((high.y - low.y) / BLOCK_M);
    for (int32_t i = 0; i < cols * rows; i++) {
        const Vec2 at = { block_middle(low.x, high.x, i % cols, cols),
                          block_middle(low.y, high.y, i / cols, rows) };
        const float x = wood->origin.x + at.x, y = wood->origin.y + at.y;
        const float foot_m = terrain_height(around->terrain, x, y) - INTO_GROUND_M;
        Shape block = shape_post((Vec3){ x, y, foot_m }, 0.5f * BLOCK_M, 0);
        block.z1 = wood->origin.z + top_round(piece, at);
        wood_add_block(piece, &block, around->colliders);
    }
}

/* the highest place of the piece over a block; -INFINITY when none of it is there */
static float top_round(const WoodPiece *piece, Vec2 middle) {
    float top_m = -INFINITY;
    for (int32_t f = 0; f < piece->face_count; f++) {
        Vec3 c[4];
        place_corners(piece, f, c);
        /* PERF: a cart has 264 faces, and few of them are over one block */
        for (int32_t i = 0; i < LOOKS_IN_BLOCK * LOOKS_IN_BLOCK && is_over_block(c, middle); i++) {
            const Vec2 share = { ((float)(i % LOOKS_IN_BLOCK) + 0.5f) / LOOKS_IN_BLOCK - 0.5f,
                                 ((float)(i / LOOKS_IN_BLOCK) + 0.5f) / LOOKS_IN_BLOCK - 0.5f };
            top_m = fmaxf(top_m, top_of_face(c, vec2_add(middle, vec2_scale(share, BLOCK_M))));
        }
    }
    return top_m;
}

static bool is_over_block(const Vec3 c[4], Vec2 middle) {
    const float half_m = 0.5f * BLOCK_M;
    return fminf(fminf(c[0].x, c[1].x), fminf(c[2].x, c[3].x)) < middle.x + half_m &&
           fmaxf(fmaxf(c[0].x, c[1].x), fmaxf(c[2].x, c[3].x)) > middle.x - half_m &&
           fminf(fminf(c[0].y, c[1].y), fminf(c[2].y, c[3].y)) < middle.y + half_m &&
           fmaxf(fmaxf(c[0].y, c[1].y), fmaxf(c[2].y, c[3].y)) > middle.y - half_m;
}

/* one without any height is not there */
void wood_add_block(WoodPiece *piece, const Shape *block, Colliders *colliders) {
    if (block->z1 <= block->z0 || piece->block_count == WOOD_BLOCKS_MAX) {
        return;
    }
    SurfaceProps surface = surface_of_timber(&piece->timber);
    if (piece->is_stone) {
        surface = SURFACE_STONE;
    }
    if (wood_is_trunk(piece)) { /* these are broader than it is: wood_log.c takes the blade's energy */
        surface.cut_j_per_m2 = LETS_BLADE_J_PER_M2;
        surface.is_trunk = true;
    }
    const ColliderId id = colliders_add(colliders, block, &surface);
    if (id != COLLIDER_NONE) {
        piece->blocks[piece->block_count++] = id;
    }
}

void wood_take_blocks(WoodPiece *piece, Colliders *colliders) {
    for (int32_t i = 0; i < piece->block_count; i++) {
        colliders_remove(colliders, piece->blocks[i]);
    }
    piece->block_count = 0;
}

/* the height of the piece over a place, -INFINITY beside it */
static float top_over(const WoodPiece *piece, Vec2 at) {
    float top_m = -INFINITY;
    for (int32_t i = 0; i < piece->face_count; i++) {
        Vec3 c[4];
        place_corners(piece, i, c);
        top_m = fmaxf(top_m, top_of_face(c, at));
    }
    return top_m;
}

static void place_corners(const WoodPiece *piece, int32_t face, Vec3 out[4]) {
    for (int32_t k = 0; k < 4; k++) {
        out[k] = wood_from_piece(piece, face_part_corner(&piece->faces[face], k));
    }
}

static float top_of_face(const Vec3 c[4], Vec2 at) {
    float top_m = -INFINITY;
    for (int32_t half = 0; half < 2; half++) { /* 0 1 2 and 1 2 3 */
        const Vec3 a = c[half], ab = vec3_sub(c[half + 1], a), ac = vec3_sub(c[half + 2], a);
        const Vec2 to = { at.x - a.x, at.y - a.y };
        const float all = ab.x * ac.y - ab.y * ac.x;
        const float b = (to.x * ac.y - to.y * ac.x) / all;
        const float d = (ab.x * to.y - ab.y * to.x) / all;
        if (b >= 0 && d >= 0 && b + d <= 1) { /* never of a triangle on its edge: NAN */
            top_m = fmaxf(top_m, a.z + b * ab.z + d * ac.z);
        }
    }
    return top_m;
}
