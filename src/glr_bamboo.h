/* glr_bamboo: draws a LookBamboo. Part of the 3D picture (glr_look.c), which owns the program and
 * the passes; here are the instances on the card and which parts of a culm there are. */
#ifndef GLR_BAMBOO_H
#define GLR_BAMBOO_H
#include "glr_gl.h"
#include "look_bamboo.h"

typedef enum {               /* as uPart in bamboo.glsl */
               BAMBOO_STEMS, /* closed dark bodies with their signs */
               BAMBOO_LEAVES,
               BAMBOO_TWIGS, /* each out of a joint of its culm, with two fans of leaves */
               BAMBOO_LITTER /* fallen leaves and sheaths; blended, after the land */
} BambooPart;

void glr_bamboo_init(void);
void glr_bamboo_shutdown(void);
void glr_bamboo_fallen(
    const LookBamboo *look); /* the dead leaves, into the texture that is bound */
void glr_bamboo_upload(const LookBamboo *look);
/* with the program in use; leaves: how many a culm has, as a share, and how much larger each is */
typedef struct {
    float share, larger;
} BambooLeafage;
void glr_bamboo_draw(GLuint program, BambooPart part, LookCulms culms, BambooLeafage leafage);
#endif
