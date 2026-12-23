/* glr_rain: draws the drops and the splashes of a Rain into the 3D picture that is bound, with the
 * program of assets/look/rain.glsl. In dry weather it does nothing. */
#ifndef GLR_RAIN_H
#define GLR_RAIN_H
#include <stdint.h>

#include "rain.h"

void glr_rain_init(void); /* the GL context of glr_init must be current */
void glr_rain_draw(uint32_t program, const Rain *rain, float back_s);
void glr_rain_shutdown(void);
#endif
