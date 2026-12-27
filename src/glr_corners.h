/* glr_corners: dark where the light of the sky cannot come in, found in the finished picture by its
 * depth (corners.glsl): under eaves and brims, in corners, where things stand on the ground. The
 * wide shade between houses is glr_sky_shade. */
#ifndef GLR_CORNERS_H
#define GLR_CORNERS_H
#include <stdbool.h>
#include <stdint.h>

#include "glr_gl.h"
#include "look_scene.h"

bool glr_corners_init(int32_t width, int32_t height); /* of the picture, pixels */
void glr_corners_shutdown(void);
/* Darkens that picture by what UNIT_DEPTH says; samples: what the picture was made of. Uses
 * UNIT_GLOW and UNIT_PICTURE. */
void glr_corners_draw(const LookScene *look, GLuint picture_fbo, GLuint samples);
#endif
