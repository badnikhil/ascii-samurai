/* glr_leaves: draws the leaves of a LookScene, those that fly and those that lie. */
#ifndef GLR_LEAVES_H
#define GLR_LEAVES_H
#include "look_scene.h"

void glr_leaves_init(void);
void glr_leaves_shutdown(void);
void glr_leaves_draw(const LookScene *look);
#endif
