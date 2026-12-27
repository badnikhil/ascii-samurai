/* glr_land: draws the land in rings round a middle, each of twice as coarse squares as the one
 * inside it. Part of the 3D picture (glr_look.c). */
#ifndef GLR_LAND_H
#define GLR_LAND_H
#include "glr_programs.h"
#include "look_scene.h"

void glr_land_init(void);
void glr_land_shutdown(void);
void glr_land_draw(const LookScene *look, LookPass pass);
#endif
