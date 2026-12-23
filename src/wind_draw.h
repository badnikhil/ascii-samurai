/* wind_draw: the wind field as arrows, a debug layer that is off by default. The length and the
 * colour of an arrow both give the speed, so a gust front is a band of long, warm-coloured
 * arrows that crosses the screen downwind. */
#ifndef WIND_DRAW_H
#define WIND_DRAW_H
#include "terrain.h"
#include "view.h"
#include "wind.h"

/* a map of the wind at 10 m, laid on the ground: one arrow per metre each way */
void wind_draw_topdown(const WindField *wind, const Terrain *terrain, const ViewFrame *frame,
                       ViewOut *out);
/* the wind in the plane of the cut, at several heights over short grass: the log profile. Wind
 * along the line of sight has no length on screen; it shows as x (away) or o (towards us). */
void wind_draw_side(const WindField *wind, const Terrain *terrain, const ViewFrame *frame,
                    ViewOut *out);
#endif
