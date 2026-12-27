/* glr_through: she is seen through what hides her. When a quarter of her or more is behind something
 * broad (a crown, a roof), that part of her is drawn over it in her own colours, as if in its
 * shade; it comes and goes softly. A rope or a twig does not hide her at all. Part of the 3D
 * picture (glr_look.c). */
#ifndef GLR_THROUGH_H
#define GLR_THROUGH_H
#include "glr_people.h"

/* Once the glr_textures are there. False with a message. */
MUST_CHECK bool glr_through_init(void);
void glr_through_shutdown(void);
/* over the finished picture (UNIT_PICTURE), by the depth of its samples (UNIT_DEPTH) */
void glr_through_draw(const LookScene *look, const GlrPeople *people);
float glr_through_figure(void); /* how far she is shown through what hides her, 0..1 */
#endif
