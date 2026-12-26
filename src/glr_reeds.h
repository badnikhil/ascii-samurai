/* glr_reeds: draws the reeds (look_reeds.h). Part of glr_look. */
#ifndef GLR_REEDS_H
#define GLR_REEDS_H
#include "look_reeds.h"

void glr_reeds_init(void);
void glr_reeds_shutdown(void);
void glr_reeds_draw(const LookReeds *look);
#endif
