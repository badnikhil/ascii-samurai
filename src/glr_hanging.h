/* glr_hanging: hangs the cloth of look_hanging.h into the 3D picture and its shadow maps. */
#ifndef GLR_HANGING_H
#define GLR_HANGING_H
#include "glr_programs.h"
#include "look_hanging.h"

void glr_hanging_init(void);
void glr_hanging_shutdown(void);
void glr_hanging_upload(const LookHangings *hangings);
void glr_hanging_draw(const LookHangings *hangings, LookPass pass);
#endif
