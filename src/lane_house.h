/* lane_house: an old town house of timber, plaster and paper: five bays, a veranda along the south,
 * a room that one looks into, a roof of tiles. After the farmhouses of Kanto; one bay is a wide ken
 * (1.6 m), a door 1.8 m high. Places as in lane_set.h. */
#ifndef LANE_HOUSE_H
#define LANE_HOUSE_H
#include "look_set.h"

/* the stone before the open door, from x, y to x, y: solid, and no higher
 * than she steps (STEP_UP_MAX_M in world.c) */
#define LANE_STEP_UP_M 0.095f
extern const Vec4 LANE_STEP_M;
void lane_house_build(LookSet *set);
#endif
