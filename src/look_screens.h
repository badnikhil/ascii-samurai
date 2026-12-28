/* look_screens: the paper doors that something went through (screens.h), for the 3D picture: their
 * tears as screens.glsl reads them, the strips of paper that hang loose along a slit, and the lamp
 * of the room behind, whose light comes out where they are open. */
#ifndef LOOK_SCREENS_H
#define LOOK_SCREENS_H
#include "sim.h"
#include "village_look.h"

struct LookScene;

/* After look_wood_collect, for the strips go behind the parts of the doors. */
void look_screens_collect(VillageLook *look, const Sim *sim, float alpha);
/* one lamp for each house with such a door, after the `lamps` that are there: how many now */
int32_t look_screens_lamps(struct LookScene *look, const Sim *sim, int32_t lamps);
#endif
