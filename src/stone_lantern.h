/* stone_lantern: a lantern of stone is four parts that only lie on each other: foot, shaft, light
 * box and cap. No blade cuts it. Whatever shoulders it hard enough brings it down, each part by
 * its own weight: from the first push on they are pieces of Wood, which knows how things fall. */
#ifndef STONE_LANTERN_H
#define STONE_LANTERN_H
#include "wood.h"

#define STONE_KG_PER_M3 2650.0f /* granite */

/* The prop comes apart where it stands. push_ns: at the height up_m over its foot. */
void stone_lantern_loosen(Wood *wood, const WoodAround *around, int32_t prop, Vec3 push_ns,
                          float up_m);
/* a cap that came down hard cracks in two; after wood_step */
void stone_lantern_crack(Wood *wood, const WoodAround *around);
#endif
