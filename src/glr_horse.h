/* glr_horse: draws the horse of look_horse.h with the net that was cut once (deer.glsl). */
#ifndef GLR_HORSE_H
#define GLR_HORSE_H
#include "glr_programs.h"
#include "look_scene.h"

void glr_horse_init(void);
void glr_horse_shutdown(void);
void glr_horse_upload(const LookScene *look);
void glr_horse_draw(const LookScene *look, LookPass pass);
void glr_horse_draw_still(const LookScene *look); /* for glr_motion: it has not moved */
#endif
