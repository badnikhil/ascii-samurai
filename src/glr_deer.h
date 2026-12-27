/* glr_deer: the herd on the card, with a shader of its own (deer.glsl). Part of the 3D picture
 * (glr_look.c). */
#ifndef GLR_DEER_H
#define GLR_DEER_H
#include "glr_programs.h"
#include "look_scene.h"

void glr_deer_init(void);
void glr_deer_shutdown(void);
void glr_deer_upload(const LookScene *look);
/* PASS_OUTLINE: whoever calls has the front faces left out */
void glr_deer_draw(const LookScene *look, LookPass pass);
#endif
