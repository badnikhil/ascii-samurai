/* view_layers: a view's three grids as the bottom layers of a glr frame. The one place that knows
 * how the view's sub-cell scroll maps to each layer; the app and the picture tests both build
 * their frames here. */
#ifndef VIEW_LAYERS_H
#define VIEW_LAYERS_H
#include "glr.h"
#include "view.h"

typedef struct {
    const Atlas *world, *fine; /* borrowed for as long as the frame is used */
} ViewAtlases;

/* pushes the world grid, the figure grid over it, both moved by out->scroll on screen, and the
 * still sky, which shows where the two leave a pixel free */
void view_out_push_layers(const ViewOut *out, ViewAtlases atlases, GlrFrame *out_frame);
#endif
