/* grass_draw: the grass as single blades, each a thin line of several cells that stands on the
 * ground, curves over by its lean and leaves the dark ground to be seen beside it. A simple first
 * drawing in both views: enough to see the field stand and sway. */
#ifndef GRASS_DRAW_H
#define GRASS_DRAW_H
#include "grass.h"
#include "terrain.h"
#include "view.h"

#define GRASS_MIN_CPM 4.0f /* zoomed out further than this a blade is less than a cell: a map */

static inline bool grass_has_blades_to_show(const Grass *grass, const ViewFrame *frame) {
    return grass->is_sown && frame->cpm >= GRASS_MIN_CPM;
}

/* Top-down: the soil in the shade under the grass, darker the thicker it stands, and the
 * green mat where it was trodden flat. Right after the
 * terrain, while there is nothing but ground in `world`; it leaves the ground's depth. */
void grass_shade_ground(const Grass *grass, const ViewFrame *frame, Grid *world);
void grass_draw_topdown(const Grass *grass, const Terrain *terrain, const ViewFrame *frame,
                        ViewOut *out);
void grass_draw_side(const Grass *grass, const Terrain *terrain, const ViewFrame *frame,
                     ViewOut *out);
#endif
