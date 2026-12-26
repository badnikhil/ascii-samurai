/* glr_sky_shade: how much of the sky each place round her sees: dark under eaves, between houses,
 * in a grove. All that stands there is drawn from above, but only when she has come into another
 * square or something else stands there; sky_shade.glsl makes the shares of it and sky_open() in
 * common.glsl reads them. It knows tops alone: a floor on posts is a block to it. */
#ifndef GLR_SKY_SHADE_H
#define GLR_SKY_SHADE_H
#include <stdbool.h>

#include "look_scene.h"

#define SKY_SHADE_DEEP_M 40.0f /* so far over and under her feet things are found */

bool glr_sky_shade_init(void);
void glr_sky_shade_shutdown(void);
/* Once a picture: where it lies, and whether it must be drawn anew. Its south-west corner from the
 * picture's origin, 1 / its side, the height that it counts from. */
Vec4 glr_sky_shade_follow(const LookScene *look);
/* True when it is due: then its target is bound, and whoever calls draws the bodies
 * with `out_from_above` as the matrix of a shadow map, and then calls glr_sky_shade_make. */
bool glr_sky_shade_begin(const LookScene *look, Mat4 *out_from_above);
void glr_sky_shade_make(void); /* with an empty VAO bound */
#endif
