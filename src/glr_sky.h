/* glr_sky: draws the sky of the 3D picture (sky.glsl). First a small picture of the clear air by
 * its height and its way round from the sun and from the moon, then a coarse picture of air and
 * clouds as the camera sees them, and from that the whole: discs, stars, letters of the clouds. */
#ifndef GLR_SKY_H
#define GLR_SKY_H
#include "glr_gl.h"
#include "look_scene.h"

/* unit: any that nothing reads while the picture is drawn */
MUST_CHECK bool glr_sky_init(int32_t unit, int32_t width, int32_t height);
void glr_sky_shutdown(void);
/* The small pictures, into framebuffers of its own: the air, and the whole sky for all that mirrors
 * it (UNIT_SKY). Not needed with LOOK_SKY off. */
void glr_sky_make(GLuint program, const LookScene *look);
/* whether the uppermost row of the picture looks over the horizon: nothing is drawn below it */
bool glr_sky_is_seen(const OrbitView *camera);
/* behind everything that is in picture_fbo already, whose depth is UNIT_DEPTH; after glr_sky_make
 */
void glr_sky_draw(GLuint program, const LookScene *look, GLuint picture_fbo);
#endif
