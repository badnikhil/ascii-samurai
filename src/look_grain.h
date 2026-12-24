/* look_grain: noise and stones as a picture that repeats without a seam, for the ground and the
 * water of the 3D view: what the shader would else work out for each pixel. */
#ifndef LOOK_GRAIN_H
#define LOOK_GRAIN_H
#include <stdint.h>

#define GRAIN_TEXELS 512
#define GRAIN_STONES 32 /* cells of stones across it */
#define GRAIN_FINE 64   /* cells of the even noise */

/* RGBA. r: rough noise of all sizes, from 8 cells across on; g: noise of one size; b: how far it is
 * to the border of a stone, in cells; a: a number of the stone's own. NULL: no memory. The caller
 * frees it. */
uint8_t *look_grain_make(void);
#endif
