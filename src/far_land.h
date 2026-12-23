/* far_land: the outline of the land too far behind her to be drawn post by post. The ground passes
 * draw the slab up to ViewFrame.slab_far_y_m without perspective, a metre as tall far off as near
 * by; from there on the land belongs to the sky's picture, seen from her eyes as the horizon is: a
 * dim ridge that hides what the sky and the sea show behind it, and shrinks with the distance. */
#ifndef FAR_LAND_H
#define FAR_LAND_H
#include "sky_air.h"
#include "terrain.h"
#include "view.h"

void far_land_draw_side(const Terrain *t, const ViewFrame *frame, SkyAir *air);
#endif
