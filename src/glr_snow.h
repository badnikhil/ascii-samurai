/* glr_snow: the flakes in the air and the prints of her feet in what lies. Part of the 3D picture
 * (glr_look.c); the snow on the ground and on things is drawn by their own shaders (snow.glsl). */
#ifndef GLR_SNOW_H
#define GLR_SNOW_H
#include "glr_gl.h"
#include "look_scene.h"

void glr_snow_init(void);
void glr_snow_shutdown(void);
/* the prints: after her and before the land, which they keep out of them; */
void glr_snow_draw_holes(GLuint program, const LookScene *look);
/* what slides off a roof, on its way down: closed bodies */
void glr_snow_draw_lumps(GLuint program, const LookScene *look);
/* and over the land, after the call above and before all that is blended */
void glr_snow_draw_lips(GLuint program, const LookScene *look);
void glr_snow_draw_fall(GLuint program, const LookScene *look, float share);
#endif
