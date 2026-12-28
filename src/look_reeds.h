/* look_reeds: the reeds along still water, for the 3D picture alone: she walks through them. Where
 * they stand follows from the land (look_land.h) and is worked out once for each. */
#ifndef LOOK_REEDS_H
#define LOOK_REEDS_H
#include <stdbool.h>
#include <stdint.h>

#include "boat.h"
#include "look_land.h"
#include "mat4.h"
#include "orbit.h"

#define REED_STEMS 9 /* of a clump */

typedef struct {
    Vec4 foot; /* metres in the world; in LookReeds.seen from the origin. w: how high they stand */
} ReedClump;

typedef struct {
    ReedClump *all, *seen; /* owned */
    int32_t count, seen_count;
    uint32_t made_for; /* LookLand.made */
    float dry, plumes; /* 0..1, by the day: straw from November to April, plumes from August on */
} LookReeds;

typedef struct {
    const LookLand *land;
    const OrbitView *camera;
    const Boat *boat;
    Vec3 origin, about;
    float aspect;
    int32_t day_of_year;
} ReedsSeen;

void look_reeds_collect(LookReeds *look, const ReedsSeen *seen);
void look_reeds_free(LookReeds *look); /* safe on a zeroed one */
#endif
