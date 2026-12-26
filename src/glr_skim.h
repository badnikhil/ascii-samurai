/* glr_skim: draws the drops that a skipped stone throws up */
#ifndef GLR_SKIM_H
#define GLR_SKIM_H
#include <stdint.h>

#include "look_scene.h"

/* blending is on; empty_vao: one without arrays */
void glr_skim_draw(uint32_t program, const LookScene *look, uint32_t empty_vao);
#endif
