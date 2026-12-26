/* look_swim: what the water does round a swimmer, for the 3D picture: the rings of her strokes and
 * her wake, drops that fly up where she strikes it, and the water that runs off her when she has
 * come out. All of it follows from hero_swim.h; nothing is stored. */
#ifndef LOOK_SWIM_H
#define LOOK_SWIM_H
#include "look_scene.h"

struct Sim;

/* in a picture with a new step of the simulation, while she floats */
void look_swim_rings(LookRings *rings, const struct Sim *sim);
/* the drops, after look_blow_collect: they are letters of the same kind */
void look_swim_drops(LookScene *look, const struct Sim *sim);
#endif
