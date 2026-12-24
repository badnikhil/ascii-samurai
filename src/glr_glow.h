/* glr_glow: the glow of the 3D picture. What is bright goes down through ever coarser copies and
 * comes back up, each time with weights that keep the middle of a light where it is, on every
 * card: the mipmaps of the drivers do not. */
#ifndef GLR_GLOW_H
#define GLR_GLOW_H
#include <stdbool.h>
#include <stdint.h>

#include "glr_gl.h"

/* for a picture of that size; `unit` is the texture unit of uGlow */
bool glr_glow_init(int32_t unit, int32_t width, int32_t height);
void glr_glow_shutdown(void);
/* with the program of glow.glsl in use; leaves the glow on its unit, and its own target and view */
void glr_glow_draw(GLuint program);
#endif
