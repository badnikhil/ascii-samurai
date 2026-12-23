/* view_side: the orthographic side projection, looking north (x east -> right,
 * z up -> up, y = depth). */
#ifndef VIEW_SIDE_H
#define VIEW_SIDE_H
#include "view.h"

void view_side_draw(const ViewScene *scene, ViewOut *out);
#endif
