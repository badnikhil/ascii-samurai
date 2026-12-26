/* glr_overlay: lays the text of the HUD over the finished 3D picture. Part of glr_look.c. */
#ifndef GLR_OVERLAY_H
#define GLR_OVERLAY_H
#include <stdint.h>

#include "glr.h"
#include "glr_look.h"

/* width, height: of the picture, in pixels; its cells are as many as those of UNIT_CELLS */
void glr_overlay_draw(const GlrLayer *text, GlrTarget target, int32_t width, int32_t height);
#endif
