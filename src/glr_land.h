/* glr_land: draws the land in rings round a middle, each of twice as coarse squares as the one
 * inside it. Part of the 3D picture (glr_look.c). */
#ifndef GLR_LAND_H
#define GLR_LAND_H
#include "glr_programs.h"
#include "look_scene.h"

void glr_land_init(void);
/* PERF: the driver makes a program ready at the first draw with it, 3 to 5 ms for each of the land's:
 * all are drawn with once at the start, into no pixel of the framebuffer that is bound, or the first
 * rain or the first crack in the ground would hold up a picture of the game. */
void glr_land_warm_up(void);
void glr_land_shutdown(void);
void glr_land_draw(const LookScene *look, LookPass pass);
#endif
