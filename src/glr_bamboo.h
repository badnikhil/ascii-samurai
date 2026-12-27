/* glr_bamboo: draws a LookBamboo. Part of the 3D picture (glr_look.c), which has the passes;
 * here are the instances on the card and which parts of a culm there are. */
#ifndef GLR_BAMBOO_H
#define GLR_BAMBOO_H
#include "glr_programs.h"
#include "look_scene.h"

void glr_bamboo_init(void);
void glr_bamboo_shutdown(void);
/* the dead leaves, into the texture that is bound */
void glr_bamboo_fallen(const LookBamboo *look);
void glr_bamboo_upload(const LookBamboo *look);
/* share_of_leaves: of all that a culm has when seen from near */
void glr_bamboo_draw(const LookScene *look, LookPass pass, float share_of_leaves);
/* half: 0 or 1, for a map that is made over two pictures */
void glr_bamboo_draw_half(const LookScene *look, LookPass pass, float share_of_leaves, int32_t half);
/* what lies under it, blended over the land */
void glr_bamboo_draw_litter(const LookScene *look, float share_of_leaves);
#endif
