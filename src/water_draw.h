/* water_draw: the water in front of what stands in it. The side view cuts the sea open where she
 * is, so its cells lie behind her; here the surface and the water down to the bed are laid over
 * her and over everything else in the cut. */
#ifndef WATER_DRAW_H
#define WATER_DRAW_H
#include "view.h"

/* after everything that can stand in the water, before what hides what is worked out */
void water_draw_side(const Terrain *t, const ViewFrame *frame, ViewOut *out);
#endif
