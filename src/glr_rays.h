/* glr_rays: what water and wet ground throw back, found by following rays through the finished
 * picture (rays.glsl). It is no more than the picture holds: what lies outside it or behind
 * something is not mirrored. */
#ifndef GLR_RAYS_H
#define GLR_RAYS_H
#include <stdbool.h>
#include <stdint.h>

#include "glr_gl.h"
#include "look_scene.h"

bool glr_rays_init(int32_t width, int32_t height);
void glr_rays_shutdown(void);
/* whether anything in the picture could mirror; if not there is nothing to draw */
bool glr_rays_has_mirror(const LookScene *look);
/* onto UNIT_PICTURE, by the samples it is made of, which cannot be written meanwhile, and
 * UNIT_DEPTH; uses UNIT_GLOW, and leaves its own target and view */
void glr_rays_draw(float quality, GLuint samples); /* 0..1, of QUALITY_TRACED */
#endif
