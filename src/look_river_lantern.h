/* look_river_lantern: the lanterns afloat, as letters and as lamps of the 3D picture. */
#ifndef LOOK_RIVER_LANTERN_H
#define LOOK_RIVER_LANTERN_H
#include "river_lantern.h"

struct LookScene;

/* Adds their lamps behind the first `lamps` of the set, and their paper to look->things. */
void look_river_lanterns_collect(struct LookScene *look, const RiverLanterns *lanterns,
                                 int32_t lamps, float alpha);
/* after look_lamps_collect: the paper of one that is out is dark */
void look_river_lanterns_glow(struct LookScene *look, const RiverLanterns *lanterns, int32_t lamps,
                              float alpha);
#endif
