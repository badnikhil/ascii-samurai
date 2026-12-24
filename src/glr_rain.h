/* glr_rain: draws the rain into the 3D picture that is bound, with the program of
 * assets/look/rain.glsl. The drops one sees there are a sample of their own, made on the graphics
 * card from the rate and the slant of the Rain and from what is topmost round her, so that there
 * can be many and fine ones; the drops of rain.c fall for the ground, the sound and the flat views.
 * In dry weather it does nothing. */
#ifndef GLR_RAIN_H
#define GLR_RAIN_H
#include <stdint.h>

#include "look_scene.h"

void glr_rain_init(void); /* the GL context of glr_init must be current */
/* the texture unit that is active holds uTops of the program */
void glr_rain_draw(uint32_t program, const LookScene *look, float share);
void glr_rain_shutdown(void);
#endif
