/* glr_village: the village on the graphics card: its faces, sent once, and the smoke over its
 * roofs. glr_look says when, and with which program and pass. */
#ifndef GLR_VILLAGE_H
#define GLR_VILLAGE_H
#include "glr_gl.h"
#include "glr_programs.h"
#include "snow_roofs.h"
#include "village_look.h"

#define GLR_VILLAGE_FAR_M 130.0f /* its middle from her: then nothing of it is in the picture */

void glr_village_init(void);
void glr_village_shutdown(void);
/* origin: what the picture counts from */
/* the slabs that slide or have slid off its roofs: before glr_village_draw */
void glr_village_show_slabs(const SnowRoofs *roofs, Vec3 origin);
void glr_village_upload(const VillageLook *village); /* once a picture, before all else here */
void glr_village_draw(const VillageLook *village, Vec3 origin, LookPass pass);
/* What of it stands round the lamp number `light` at `at`, from the origin: throws its shadows.
 * With the program in use, whose uFrom is at `from_at`. */
void glr_village_draw_round(const VillageLook *village, Vec3 origin, int32_t light, Vec3 at,
                            GLint from_at);
/* the same as the first, blended over the picture; uSmoke[] is at `smoke_at` */
void glr_village_draw_smoke(const VillageLook *village, Vec3 origin, GLint smoke_at);
#endif
