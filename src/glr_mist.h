/* glr_mist: mist in the air of the 3D picture, lit by sun, moon and lamps, with the shadows of
 * what stands in it (mist.glsl). */
#ifndef GLR_MIST_H
#define GLR_MIST_H
#include <stdbool.h>
#include <stdint.h>

#include "glr_gl.h"
#include "look_scene.h"

MUST_CHECK bool glr_mist_init(int32_t width, int32_t height); /* of the picture */
void glr_mist_shutdown(void);
/* over the finished picture in `picture_fbo`, before its glow; nothing when the air is clear */
void glr_mist_draw(const LookScene *look, GLuint picture_fbo);
#endif
