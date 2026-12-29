/* look_boat: the boat and its oar in the picture, of the same faces as the wooden things of the
 * village; what its hull and its blade do to the water; and the drops that fall from the blade. */
#ifndef LOOK_BOAT_H
#define LOOK_BOAT_H
#include "look_rings.h"
#include "village_look.h"

struct LookScene;
struct Sim;

/* after look_wood_collect */
void look_boat_collect(VillageLook *look, const struct Sim *sim, float alpha);
void look_boat_rings(LookRings *rings, const struct Sim *sim); /* in a new step of the simulation */
void look_boat_drops(struct LookScene *look, const struct Sim *sim); /* with those of look_swim */
#endif
