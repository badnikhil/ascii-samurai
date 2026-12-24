/* lane_garden: what stands round the house: stepping stones, the stone lantern, rocks and irises at
 * the pond, a fence of bamboo with a roofed gate, clipped shrubs, a water basin. Few things, and
 * open ground between them. Places as in lane_set.h. */
#ifndef LANE_GARDEN_H
#define LANE_GARDEN_H
#include "look_set.h"

#define LANE_FENCE_M 1.0f /* so high */
#define LANE_FENCES 3
#define LANE_ROCKS 7
#define LANE_SHRUBS 5

extern const Vec4 LANE_FENCE_LINES[LANE_FENCES]; /* from x, y to x, y */
extern const Vec4 LANE_GATE_POSTS;               /* the two, x, y and x, y */
extern const Vec4 LANE_ROCKS_M[LANE_ROCKS];      /* x, y, half the breadth, height */
extern const Vec4 LANE_SHRUBS_M[LANE_SHRUBS];    /* the same */
extern const Vec3 LANE_BASIN_M;
void lane_garden_build(LookSet *set);
#endif
