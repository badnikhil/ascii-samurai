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
/* PERF: the far shadow map is made anew over two pictures, a half in each, while the one before is
 * read. At once only when that one would be wrong. */
typedef enum { FAR_FIRST_HALF, FAR_SECOND_HALF, FAR_WHOLE } FarShadowPart;

bool glr_frame_shadows_init(void); /* the shadow maps; false with a message */
void glr_frame_shutdown(void);
size_t glr_frame_bytes(void); /* its size, for the check against the shaders */
/* until it is called with NULL the shaders have this matrix in place of that of the near shadows */
void glr_frame_lend_shadow(const Mat4 *other);
/* 0..1: how strong the shadows of sun, moon and bolt are drawn; at 0 their maps stay empty */
float glr_frame_shadows_drawn(const LookScene *look);
void glr_frame_begin_near_shadow(void); /* what is drawn after it goes into the near map */
/* The same for the far one, until glr_frame_end_far_shadow(); tells what is to be drawn of it now. */
FarShadowPart glr_frame_begin_far_shadow(void);
void glr_frame_end_far_shadow(void);
/* also binds it, for all that is drawn after it */
void glr_frame_upload(const LookScene *look, int32_t width, int32_t height);
#endif
