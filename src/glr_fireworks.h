/* glr_fireworks: the stars, trails and smoke of all shells, each a letter that the card places by
 * itself: fireworks.glsl works out where it has got to since the burst. Nothing is kept. */
#ifndef GLR_FIREWORKS_H
#define GLR_FIREWORKS_H
#include "look_scene.h"

/* blended over the picture that is bound; between glr_programs_mirror(true) and (false): what the
 * water shows of them */
void glr_fireworks_draw(const LookScene *look, uint32_t empty_vao);
#endif
