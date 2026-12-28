/* reed_beds: where reeds may stand along still water: in beds of some metres with open shore between
 * them. The picture grows them there (look_reeds.c); a boat lies where there are none. */
#ifndef REED_BEDS_H
#define REED_BEDS_H
#include <stdbool.h>

#include "noise.h"
#include "vec.h"

#define REED_BED_M 7.0f
#define REED_BED_FROM 0.47f
#define REEDS_SEED 0x4eedu

static inline bool reed_bed_at(Vec2 at) {
    return noise2(at.x / REED_BED_M, at.y / REED_BED_M, REEDS_SEED) > REED_BED_FROM;
}
#endif
