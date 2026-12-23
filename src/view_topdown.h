/* view_topdown: the oblique top-down projection (x east -> right, y north ->
 * up, z up -> up, foreshortened). */
#ifndef VIEW_TOPDOWN_H
#define VIEW_TOPDOWN_H
#include "view.h"

void view_topdown_draw(const ViewScene *scene, ViewOut *out);
#endif
