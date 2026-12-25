/* lane_roof: the tiled roof of the house of the lane (lane_house.h), with its ridge and gables. */
#ifndef LANE_ROOF_H
#define LANE_ROOF_H
#include "look_set.h"
#include "set_build.h"

#define LANE_RIDGE_M 4.75f
extern const SetWeave LANE_BEAMS; /* old timber: in the roof and in the walls under it */
void lane_roof_build(LookSet *set);
#endif
