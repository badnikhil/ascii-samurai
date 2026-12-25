/* glr_blow: draws the letters of a blow (look_blow.h) into the 3D picture that is bound, with the
 * program of assets/look/blow.glsl. Without a blow it does nothing. */
#ifndef GLR_BLOW_H
#define GLR_BLOW_H
#include <stdint.h>

#include "look_scene.h"

void glr_blow_init(void); /* the GL context of glr_init must be current */
void glr_blow_draw(uint32_t program, const LookScene *look);
void glr_blow_shutdown(void);
#endif
