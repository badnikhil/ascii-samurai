/* lane_room: the inside of the house of the lane: a floor of boards, a sunken hearth in it with a
 * kettle over the fire; mats, an alcove with a scroll and her host's swords, an oil lamp, a chest,
 * bedding, a low table. Places as in lane_set.h. The
 * flames themselves are in look_house.h. */
#ifndef LANE_ROOM_H
#define LANE_ROOM_H
#include "look_set.h"

#define LANE_HEARTH_M { -0.40f, 5.25f } /* its middle: she sits before it, and is seen over the paper */
#define LANE_HEARTH_HALF_M 0.50f        /* with its frame */
#define LANE_ASH_M 0.36f                /* so high lies the ash, under the floor */
#define LANE_KETTLE_M 0.92f
#define LANE_SEAT_M 1.15f               /* from the middle of the fire */

/* what stands on the floor: west, south, east, north, and how high */
typedef struct {
    Vec4 at;
    float high_m;
} LaneThing;
#define LANE_THINGS 5
extern const LaneThing LANE_THINGS_M[LANE_THINGS]; /* chest, bedding, table, oil lamp, alcove */
void lane_room_build(LookSet *set);
#endif
