/* wood_burn: wooden things of the village, and pieces of them (wood.h), that catch fire. What
 * flames heat long enough catches, thin slats soon and thick posts late; the fire climbs it, blackens it
 * and lights what is beside it. It burns the longer the heavier it is. What stands in the ground
 * breaks at its foot when that is eaten through; what lies there burnt out crumbles away, and a
 * black stump stays.
 *
 * True wood takes minutes for all of this. TASTE: here it goes some twenty times as fast. Houses
 * and bamboo do not burn.
 *
 * Trees (wood_tree_burn.c): a green one is hard to light, a crown that lies there goes up fast. Its
 * leaves burn away and its trunk stays, black. */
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
/* the same flame at a crown that lies on the ground, held within its twigs */
void wood_burn_touch_crown(Wood *wood, Vec3 at, float dt_s);

/* for the files of this module */
#define WOOD_FELT_EVERY 8 /* PERF: steps */
/* What the heat of a thing (0..1: then it catches) is after WOOD_FELT_EVERY steps more. plot: the
 * ground it stands or lies on; catches_s: so long it takes in full heat. */
float wood_heated(float heat, const Flames *flames, const Plot *plot, float catches_s);
/* the trees that stand near her: one that catches becomes a piece that stands */
void wood_tree_heat(Wood *wood, const WoodAround *around, const Flames *flames);
/* one step of a piece of a tree */
void wood_tree_burn(Wood *wood, int32_t number, const WoodAround *around, const Flames *flames,
                    float dt_s);
int32_t wood_tree_flames(const Wood *wood, const WoodPiece *piece, Vec3 out_feet[WOOD_FLAMES]);
#endif
