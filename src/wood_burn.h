/* wood_burn: wooden things of the village, and pieces of them (wood.h), that catch fire. What
 * flames heat long enough catches, thin slats soon and thick posts late; the fire climbs it, blackens it
 * and lights what is beside it. It burns the longer the heavier it is. What stands in the ground
 * breaks at its foot when that is eaten through; what lies there burnt out crumbles away, and a
 * black stump stays.
 *
 * True wood takes minutes for all of this. TASTE: here it goes some twenty times as fast. Houses,
 * trees and bamboo do not burn. */
#ifndef WOOD_BURN_H
#define WOOD_BURN_H
#include "flames.h"
#include "wood.h"

/* in each step of the sim while anything burns or is still hot */
void wood_burn_step(Wood *wood, const WoodAround *around, const Flames *flames, float dt_s);
/* a small flame held to a prop for dt_s, as by an arrow that burns: it warms by the rule above */
void wood_burn_touch(Wood *wood, const Village *village, int32_t prop, float dt_s);
/* the flames on a piece, from none to WOOD_FLAMES of them; feet in the world, how long now */
int32_t wood_flames(const Wood *wood, const WoodPiece *piece, Vec3 out_feet[WOOD_FLAMES]);
float wood_flame_m(const WoodPiece *piece);
#endif
