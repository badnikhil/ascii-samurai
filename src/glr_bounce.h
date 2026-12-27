/* glr_bounce: the light that lit things throw onto what is near them, and the light of the sky with
 * its colours, where nothing is in the way (bounce.glsl). After a picture is finished its colours go
 * into a grid of cells round her, and rays through that grid find what each place gets; the shaders
 * read it in the next picture (bounced() in seen.glsl). */
#ifndef GLR_BOUNCE_H
#define GLR_BOUNCE_H
#include <stdbool.h>
#include <stdint.h>

#include "look_scene.h"

/* #defines, for the shaders get them too */
#define BOUNCE_CELL_M 0.2f
#define BOUNCE_CELLS 128 /* to the east and to the north */
#define BOUNCE_LAYERS 32

bool glr_bounce_init(int32_t width, int32_t height);
void glr_bounce_shutdown(void);
/* from UNIT_PICTURE and UNIT_DEPTH; uses UNIT_GLOW, and leaves its own target and view */
void glr_bounce_draw(const LookScene *look);
/* some of the light round her is not known yet: only before the first picture is shown */
bool glr_bounce_waits(const LookScene *look);
#endif
