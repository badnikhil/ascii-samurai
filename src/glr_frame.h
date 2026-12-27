/* glr_frame: what every shader of the 3D picture is told once a picture: the block Frame of
 * common.glsl. */
#ifndef GLR_FRAME_H
#define GLR_FRAME_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "glr_gl.h"
#include "look_scene.h"

#define SHADOW_NEAR_TEXELS 2048 /* 5 mm each */
#define SHADOW_FAR_TEXELS 2048 /* PERF: with 4096 bamboo and trees took 0.5 ms more */
#define SHADOW_DEEP_M 160.0f /* half the depth of the maps */

void glr_frame_init(void);
/* one for each map; false with a message */
bool glr_frame_shadow_targets(GLuint out_fbo[2]);
void glr_frame_shutdown(void);
size_t glr_frame_bytes(void); /* its size, for the check against the shaders */
/* until it is called with NULL the shaders have this matrix in place of that of the near shadows */
void glr_frame_lend_shadow(const Mat4 *other);
/* whether the far shadow map is to be drawn in this picture */
bool glr_frame_draws_far_shadow(void);
/* also binds it, for all that is drawn after it */
void glr_frame_upload(const LookScene *look, int32_t width, int32_t height);
#endif
