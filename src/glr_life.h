/* glr_life: draws the koi and the fireflies of a LookLife into the 3D picture that is bound, with
 * the programs of assets/look/koi.glsl and fireflies.glsl. Without any it does nothing. */
#ifndef GLR_LIFE_H
#define GLR_LIFE_H
#include <stdint.h>

#include "look_life.h"
#include "look_scene.h"

void glr_life_init(void); /* the GL context of glr_init must be current */
/* the light of the fireflies into the texture that is bound, made by the first call */
void glr_life_light_init(void);
void glr_life_upload_light(const LookLife *life);
/* the bodies under water, then the rings on it; blending is on */
void glr_life_draw_koi(uint32_t program, const LookLife *life);
/* over the solid picture: the one in her hand, the drops, the water over the hand */
void glr_life_draw_catch(uint32_t program, const LookLife *life);
void glr_life_draw_fireflies(uint32_t program, const LookLife *life);
void glr_life_draw_seeds(const LookScene *look); /* of the grass, in dry air */
void glr_life_shutdown(void);
#endif
