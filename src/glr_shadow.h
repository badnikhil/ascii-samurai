/* glr_shadow: the renderer's shadow pass, run before the glyph pass. For every cell of the figure
 * grid it works out how much of the sun, or the moon, reaches three things that may show there: in
 * red the ground (the world grid), in green the figure or blade of that cell, in blue the hero. It
 * follows the light from the cell's place in the world: over the land, whose heights are a texture,
 * and past each thing that casts a shadow. Only for glr.c. */
#ifndef GLR_SHADOW_H
#define GLR_SHADOW_H
#include <stdbool.h>

#include "grid.h"
#include "must_check.h"
#include "shadow.h"

#define GLR_SUNLIT_SCALE 2 /* cells of the result to one of the world grid, each way */
/* where the result is bound for the glyph pass; the pass's own textures have the next units */
#define GLR_SUNLIT_UNIT 20

/* the sizes of the two grids are fixed here; both have a depth */
MUST_CHECK bool glr_shadow_init(const Grid *world, const Grid *figures);
void glr_shadow_draw(const Shadows *shadows, const Grid *world, const Grid *figures);
void glr_shadow_shutdown(void);
#endif
