/* glr_grass: draws the blades of grass, instanced on the tiles of a LookScene, and what was cut.
 * Part of the 3D picture (glr_look.c). */
#ifndef GLR_GRASS_H
#define GLR_GRASS_H
#include "look_scene.h"

void glr_grass_init(void);
void glr_grass_shutdown(void);
void glr_grass_upload(const LookScene *look);
/* share_of_blades: of all of them; bigger: how much larger their letters */
void glr_grass_draw(const LookScene *look, float share_of_blades, float bigger);
#endif
