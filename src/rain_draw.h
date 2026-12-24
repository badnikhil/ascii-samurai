/* rain_draw: the drops and splashes of a Rain in the two flat views, on the figure grid, where the
 * world shows between them. The 3D picture has its own (glr_rain.h). */
#ifndef RAIN_DRAW_H
#define RAIN_DRAW_H
#include "rain.h"
#include "view.h"

void rain_draw_topdown(const Rain *rain, const ViewFrame *frame, ViewOut *out);
void rain_draw_side(const Rain *rain, const ViewFrame *frame, ViewOut *out);
#endif
