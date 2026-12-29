/* wood_lantern: what a fall does to a paper lantern. Its frame is pressed flat where it lands and
 * stays so, and its paper tears. */
#ifndef WOOD_LANTERN_H
#define WOOD_LANTERN_H
#include "wood.h"

/* What of it is in the ground is pressed up out of it, and the rest with it, less and less upwards.
 * `origin` is Wood.origin. */
void wood_lantern_press(WoodPiece *piece, Vec3 origin, const Terrain *terrain);
void wood_lantern_tear(WoodPiece *piece);
/* one step of a lantern that hangs from a post which is a piece; from Wood.origin: its hook */
void wood_lantern_swing(WoodPiece *piece);
Vec3 wood_lantern_hook(const WoodPiece *piece);
/* The arms of lantern posts that hit their stump hard with it (WoodPiece.snaps) break off beside
 * the post. Else its top would hang there by the arm, upright beside the stump. */
void wood_lantern_break_arms(Wood *wood, const WoodAround *around);
#endif
