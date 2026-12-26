/* lane_room: the inside of the house of the lane: a floor of boards, a sunken hearth in it with a
 * kettle over the fire, an oil lamp, a chest, bedding, a low table. Places as in lane_set.h. The
 * flames themselves are in look_house.h. */
#ifndef LANE_ROOM_H
#define LANE_ROOM_H
#include "look_set.h"

#define LANE_HEARTH_M { -2.70f, 4.75f } /* its middle */
#define LANE_HEARTH_HALF_M 0.50f        /* with its frame */
#define LANE_ASH_M 0.36f                /* so high lies the ash, under the floor */
#define LANE_SEAT_M 0.92f               /* from the middle of the fire */

/* what stands on the floor: west, south, east, north, and how high */
typedef struct {
    Vec4 at;
    float high_m;
} LaneThing;
#define LANE_THINGS 4
extern const LaneThing LANE_THINGS_M[LANE_THINGS]; /* chest, bedding, table, oil lamp */
void lane_room_build(LookSet *set);
#endif
