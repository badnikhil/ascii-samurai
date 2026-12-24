/* clippings_draw: the cut tops of the grass in the two flat views, a character for each. */
#ifndef CLIPPINGS_DRAW_H
#define CLIPPINGS_DRAW_H
#include "clippings.h"
#include "view.h"

void clippings_draw_topdown(const Clippings *clippings, double calendar_day, const ViewFrame *frame,
                            ViewOut *out);
void clippings_draw_side(const Clippings *clippings, double calendar_day, const ViewFrame *frame,
                         ViewOut *out);
#endif
