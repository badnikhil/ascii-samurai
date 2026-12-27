/* look_wood: the pieces of wood.h in the picture: the same faces with the same letters that the
 * thing had when it was whole, where they are now. */
#ifndef LOOK_WOOD_H
#define LOOK_WOOD_H
#include "village_look.h"
#include "wood.h"

/* after village_look_collect; alpha: between the last two steps */
void look_wood_collect(VillageLook *look, const Wood *wood, float alpha);
#endif
