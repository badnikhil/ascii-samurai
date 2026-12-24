/* glr_fall: draws the waterfall into the 3D picture that is bound, with the programs of
 * assets/look/fall_*.glsl. What stands still goes to the card once. Without a waterfall it does
 * nothing. */
#ifndef GLR_FALL_H
#define GLR_FALL_H
#include <stdint.h>

#include "look_scene.h"

void glr_fall_init(void); /* the GL context of glr_init must be current */
/* Sends a new fall to the card. first_unit and the one after it hold uFallWays and uPoolWays. */
void glr_fall_upload(const LookScene *look, uint32_t first_unit);
/* the program is in use, with its uPass and uMirror; is_picture: it is seen, not a shadow map */
void glr_fall_draw_rock(uint32_t program, const LookScene *look, bool is_picture);
typedef struct {
    uint32_t leaf, basin, stream, sheet, water, pool, mist; /* programs */
} FallPrograms;
/* over the finished land; blending is on and depth is not written */
void glr_fall_draw_water(const FallPrograms *programs, const LookScene *look, bool is_light);
void glr_fall_shutdown(void);
#endif
