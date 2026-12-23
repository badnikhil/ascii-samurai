/* view_topdown: the oblique top-down projection (x east -> right, y north ->
 * up, z up -> up, foreshortened). */
#ifndef VIEW_TOPDOWN_H
#define VIEW_TOPDOWN_H
#include "view.h"

#define OBLIQUE_Z 0.7f /* a metre of height rises this many metres of depth up the screen */

void view_topdown_frame(ViewFrame *frame, Vec3 look_at);
void view_topdown_draw(const ViewScene *scene, const ViewFrame *frame, ViewOut *out);
#endif
