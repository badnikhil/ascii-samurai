/* terrain_draw: the bare ground and the sea in both views, the first thing drawn in each. What a
 * cell looks like is ground_look's; here is where on the picture it goes. */
#ifndef TERRAIN_DRAW_H
#define TERRAIN_DRAW_H
#include "biomes.h"
#include "clock.h"
#include "view.h"

/* every cell of the world grid; on the map with the streams and paths, which are narrower than a
 * cell */
void terrain_draw_topdown(MappedLand land, const SimClock *clock, const ViewFrame *frame,
                          ViewOut *out);
/* the ground cut open at the focus, the sea in front of its bed, and the land up to SLAB_FAR_M
 * behind that rises above the cut */
void terrain_draw_side(MappedLand land, const SimClock *clock, const ViewFrame *frame,
                       ViewOut *out);
#endif
