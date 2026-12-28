/* wood_bolt: what lightning does to a tree or a pole (wood.h). */
#ifndef WOOD_BOLT_H
#define WOOD_BOLT_H
#include "wood.h"

#define WOOD_THIN_TREE_M 0.10f /* the radius of a trunk that breaks */

typedef struct { /* the part of a trunk or a pole that bursts, in the world */
    Vec3 low, high;
    float radius_m;
    uint32_t seed;
} WoodStem;

/* A tree that stands: a slab and splinters fly off it and its crown catches fire. A thin one
 * breaks. */
void wood_tree_struck(Wood *wood, const WoodAround *around, int32_t tree);
/* splinters alone, some of them alight */
void wood_splinter(Wood *wood, const WoodAround *around, const Timber *timber,
                   const WoodStem *stem);
#endif
