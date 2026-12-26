/* glr_through: she is seen through whatever hides her: a crown, a roof, a beam. Where something
 * broad stands before her she is a figure in one dim colour, still made of her own letters; a rope
 * or a twig does not hide her at all. Part of the 3D picture (glr_look.c). */
#ifndef GLR_THROUGH_H
#define GLR_THROUGH_H
#include "glr_people.h"

typedef struct {
    GLuint samples_fbo; /* the picture as it was drawn */
    int32_t width, height;
} GlrThroughConfig;

/* Once the glr_textures are there. False with a message. */
MUST_CHECK bool glr_through_init(void);
void glr_through_shutdown(void);
/* over the finished picture (UNIT_PICTURE); it fetches the depth it needs from the samples */
void glr_through_draw(const LookScene *look, const GlrPeople *people,
                      const GlrThroughConfig *config);
#endif
