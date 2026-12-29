/* look_screens: the paper doors that something went through (screens.h), for the 3D picture: their
 * tears as screens.glsl reads them, the strips of paper that hang loose along a slit, and the lamp
 * of the room behind, whose light comes out where they are open. */
#ifndef LOOK_SCREENS_H
#define LOOK_SCREENS_H
#include "sim.h"
#include "village_look.h"

struct LookScene;

/* Before look_wood_collect: takes the doors as they were built out of the village. */
void look_screens_hide(VillageLook *look, const Sim *sim);
/* is the half of the door of that house torn that slides open? Then it is drawn here. */
bool look_screens_has_way_in(const Sim *sim, int32_t house);
/* does one see into that house? */
bool look_screens_shows_room(const struct LookScene *look, const Sim *sim, int32_t house);
/* After it, for the strips go behind the parts of the doors. */
void look_screens_collect(VillageLook *look, const Sim *sim, float alpha);
/* one lamp for each house that one sees into, after the `lamps` that are there: how many now */
int32_t look_screens_lamps(struct LookScene *look, const Sim *sim, int32_t lamps);
#endif
