/* view_layers: a view's grids as the bottom layers of a glr frame. The one place that knows
 * how the view's sub-cell scroll maps to each layer; the app and the picture tests both build
 * their frames here. */
#ifndef VIEW_LAYERS_H
#define VIEW_LAYERS_H
#include "glr.h"
#include "view.h"

typedef struct {
    const Atlas *world, *fine, *hero; /* borrowed for as long as the frame is used */
} ViewAtlases;

/* pushes the world grid, the figure grid over it, and the hero's grid on top of both; the first two
 * move by out->scroll on the screen, hers by out->hero_scroll. The still sky comes last: it shows
 * where the grids before it leave a pixel free, so one pushed after it would have stars shining
 * through */
void view_out_push_layers(const ViewOut *out, ViewAtlases atlases, GlrFrame *out_frame);
#endif
