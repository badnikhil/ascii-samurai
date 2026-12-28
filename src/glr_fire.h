/* glr_fire: everything of a fire that flies, and the sparks of a blade: ALL_PARTICLES places and
 * speeds in a buffer of the card, those of a fire in the grass last. fire_step.glsl moves them, one step for each of the simulation;
 * fire.glsl draws each as a letter that glows, some as a soft puff of light or smoke. */
#ifndef GLR_FIRE_H
#define GLR_FIRE_H
#include "look_scene.h"

void glr_fire_init(void);
bool glr_fire_keeps(uint32_t step_program); /* links it to write into the buffer */
void glr_fire_step(const LookScene *look);
void glr_fire_draw(const LookScene *look); /* blended over the picture that is bound */
void glr_fire_shutdown(void);
#endif
