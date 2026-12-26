/* look_swim: what the water does round her, for the 3D picture: rings that go out from wherever she
 * strikes it and drift with the current, drops that fly up there, and the water that runs off her
 * when she has come out. All of it follows from the marks of hero_swim.h; nothing is stored. */
#ifndef LOOK_SWIM_H
#define LOOK_SWIM_H
#include "look_scene.h"

struct Sim;

/* the rings: x, y from the picture's origin, how wide, metres, and how high, 0..1 */
void look_swim_rings(LookScene *look, const struct Sim *sim);
/* the drops, after look_blow_collect: they are letters of the same kind */
void look_swim_drops(LookScene *look, const struct Sim *sim);
#endif
