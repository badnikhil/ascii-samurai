/* trees_draw: the trees in the two flat views, as plain trunks: what she cannot walk through. Their
 * crowns are in the 3D view only (look_trees.h). */
#ifndef TREES_DRAW_H
#define TREES_DRAW_H
#include "trees.h"
#include "view.h"

void trees_draw_topdown(const Trees *trees, const Terrain *terrain, const ViewFrame *frame,
                        ViewOut *out);
void trees_draw_side(const Trees *trees, const Terrain *terrain, const ViewFrame *frame,
                     ViewOut *out);
#endif
