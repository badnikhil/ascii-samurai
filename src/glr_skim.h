/* glr_skim: draws the rings and drops of a skipped stone, and the moon's image that they break */
#ifndef GLR_SKIM_H
#define GLR_SKIM_H
#include <stdint.h>

#include "look_scene.h"

/* blending is on; empty_vao: one without arrays */
void glr_skim_draw(uint32_t program, const LookScene *look, uint32_t empty_vao);
#endif
