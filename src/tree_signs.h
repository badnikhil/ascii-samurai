/* tree_signs: the characters that needles, leaves and bark are made of. They are laid out once, as
 * patterns for a cloud of a certain size, and every cloud of that size in the world wears one. In
 * a pattern no two strokes cross: a sign that would touch another is left out, so each is there
 * whole or not at all. That is worked out in the plane of the picture, which works because the
 * camera of the world view never turns. */
#ifndef TREE_SIGNS_H
#define TREE_SIGNS_H
#include <stdbool.h>
#include <stdint.h>

#include "must_check.h"
#include "trees.h"
#include "vec.h"

typedef enum {
    FOLIAGE_PINE,
    FOLIAGE_CEDAR,
    FOLIAGE_MAPLE,
    FOLIAGE_CHERRY,
    FOLIAGE_WEEPING, /* the leaves of one */
    FOLIAGE_BLOSSOM, /* from here on flowers, as tree_signs.glsl and tree_body.glsl know */
    FOLIAGE_WEEPING_BLOSSOM,
    FOLIAGES
} Foliage;
Foliage tree_signs_foliage(TreeKind kind, bool in_bloom);
/* clouds of the left, the middle and the right of a tree: needles point outwards */
#define SIGN_SIDES 3
#define SIGN_SIZES 4                         /* the smallest is for flowers only */
extern const float SIGN_CLOUD_M[SIGN_SIZES]; /* half the breadth that a pattern is made for */
/* near: small signs, many; far: larger ones, a third as many; and twice
 * more such a step, so that a sign is about as large in the picture wherever its tree stands */
typedef enum { SIGNS_NEAR, SIGNS_FAR, SIGNS_FARTHER, SIGNS_FARTHEST, SIGN_RANGES } SignRange;

#define SIGN_PATTERNS (FOLIAGES * SIGN_SIDES * SIGN_SIZES)
#define BARK_ROWS 20 /* on a piece of wood, from its thick end */
#define BARK_COLS 8

typedef struct { /* as the vertex shader reads it */
    /* on a cloud: a place on its side towards the eye, the unit disc as the picture shows it, and
     * metres from there in the plane of the picture. On wood: column and row, and 0 */
    Vec2 on, aside_m;
    float turn_rad, tall_m; /* clockwise from upright; the height of its cell */
    float light;            /* a part of that of its cloud */
    float glyph;            /* code - 32 */
    uint32_t seed;
} TreeSign;

typedef struct {
    int32_t first, count;
} SignRun;

typedef struct {
    TreeSign *signs; /* owned */
    int32_t count;
    SignRun foliage[SIGN_PATTERNS][SIGN_RANGES], bark[SIGN_RANGES];
} TreeSigns;

MUST_CHECK bool tree_signs_make(TreeSigns *out);
void tree_signs_free(TreeSigns *signs); /* safe on a zeroed one */

/* the pattern for a cloud: side is how far to the right of its trunk it is, -1 .. 1 */
int32_t tree_signs_pattern(Foliage foliage, float side, float half_m);
#endif
