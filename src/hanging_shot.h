/* hanging_shot: an arrow through cloth that hangs (hanging.h): it leaves a hole, takes the cloth
 * along a little, and lights it if it burns itself. */
#ifndef HANGING_SHOT_H
#define HANGING_SHOT_H
#include "hanging.h"

/* one step of its way, metres in the world */
void hanging_shot(HungCloth *hung, Vec3 from, Vec3 to, bool burns);
#endif
