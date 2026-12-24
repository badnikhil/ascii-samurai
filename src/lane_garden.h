/* lane_garden: what stands round the house: stepping stones, the stone lantern, rocks and irises at
 * the pond, a fence of bamboo with a roofed gate, clipped shrubs. Few things, and
 * open ground between them. Places as in lane_set.h. */
#ifndef LANE_GARDEN_H
#define LANE_GARDEN_H
#include "look_set.h"

#define LANE_FENCE_M 1.0f /* so high */
#define LANE_FENCES 3
#define LANE_ROCKS 3
#define LANE_SHRUBS 5

extern const Vec4 LANE_FENCE_LINES[LANE_FENCES]; /* from x, y to x, y */
extern const Vec4 LANE_GATE_POSTS;               /* the two, x, y and x, y */
extern const Vec4 LANE_ROCKS_M[LANE_ROCKS];      /* x, y, half the breadth, height */
extern const Vec4 LANE_SHRUBS_M[LANE_SHRUBS];    /* the same */
#define LANE_SHORE_MAX 48
typedef struct { /* a field stone at the pond, low enough to step on */
    Vec3 foot,
        size; /* half its length and breadth, and how high its upper face lies over the foot */
    int32_t seed;
} ShoreStone;
int32_t lane_shore(ShoreStone stones[LANE_SHORE_MAX]); /* how many there are */
void lane_garden_build(LookSet *set);
/* one of them, for any set: a flat field stone, and a broken one (x, y, half its breadth, height)
 */
void garden_flat_stone(LookSet *set, Vec3 foot, Vec3 size, int32_t seed);
void garden_boulder(LookSet *set, Vec4 at_size, int32_t seed);
#endif
