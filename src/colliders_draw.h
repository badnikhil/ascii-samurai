/* colliders_draw: the colliders that are props, as plain boxes, in both views. A tree or a house
 * draws itself; its colliders are not seen. */
#ifndef COLLIDERS_DRAW_H
#define COLLIDERS_DRAW_H
#include "colliders.h"
#include "view.h"

void colliders_draw_topdown(const Colliders *c, const Terrain *terrain, const ViewFrame *frame,
                            ViewOut *out);
void colliders_draw_side(const Colliders *c, const Terrain *terrain, const ViewFrame *frame,
                         ViewOut *out);
#endif
