/* glr_rings: the field of waves on the water round her, kept and stepped by the card (rings.glsl);
 * ring_slope() in common.glsl reads it. */
#ifndef GLR_RINGS_H
#define GLR_RINGS_H
#include <stdbool.h>

#include "look_scene.h"

/* #defines, for the shaders get them too */
#define RINGS_TEXELS 1024 /* a side; a power of two */
#define RINGS_TEXEL_M 0.025
#define RINGS_M 25.6 /* a side */

bool glr_rings_init(void);
void glr_rings_shutdown(void);
/* for the block Frame: what a place from the origin is on the field, x and y; z: 1 if there is
 * anything to see */
Vec4 glr_rings_place(const LookScene *look);
/* as many steps as the time since the last picture asks for; leaves its own target and view */
void glr_rings_step(const LookScene *look);
#endif
