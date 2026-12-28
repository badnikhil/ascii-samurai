/* glr_fowl: the birds on the card: all of them are one draw of one net, which fowl.glsl bends into
 * a sparrow, a crow or a heron. Part of the 3D picture (glr_look.c). */
#ifndef GLR_FOWL_H
#define GLR_FOWL_H
#include "glr_programs.h"
#include "look_scene.h"

void glr_fowl_init(void);
void glr_fowl_shutdown(void);
void glr_fowl_upload(const LookScene *look);
void glr_fowl_draw(const LookScene *look, LookPass pass);
#endif
