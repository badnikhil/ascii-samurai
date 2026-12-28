/* lane_set: a night corner of a village: a low house with a tiled roof and lit paper doors,
 * lanterns, a pine, flat stones along the way and a black pond. Places are metres from LANE_AT_M;
 * the camera looks north-north-east. */
#ifndef LANE_SET_H
#define LANE_SET_H
#include "look_set.h"

#define LANE_AT_M { 64.0f, 64.0f }
#define LANE_HOUSE_WEST_M -6.4f
#define LANE_HOUSE_EAST_M 1.6f
#define LANE_HOUSE_SOUTH_M 2.9f
#define LANE_HOUSE_NORTH_M 6.6f
#define LANE_DECK_M 0.9f /* the veranda before the house is so deep */
#define LANE_FLAGS 9
#define LANE_FLAG_UP_M 0.08f                      /* so high the flat stones lie on the ground */
#define LANE_POND_M { 0.75f, -2.2f, 3.4f, 1.95f } /* its middle, half its size */
#define LANE_POND_DEEP_M 0.7f

/* the axle of the water knocker, its foot, and the way of its mouth: over the pond, and across the
 * picture */
#define LANE_KNOCKER_M { -1.13f, -0.625f, 0 }
#define LANE_KNOCKER_WAY { 0.866f, -0.5f }

extern const Vec4 LANE_STONES[]; /* the flat ones: x, y, half their length and breadth */
extern const Vec3 LANE_PINE_M, LANE_LANTERN_M; /* their feet */
void lane_dress(LookSet *set);
void lane_dress_house_and_garden(LookSet *set);
#endif
