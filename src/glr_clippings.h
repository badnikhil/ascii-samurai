/* glr_clippings: draws the cut tops of the grass into the 3D picture, each as a few characters. */
#ifndef GLR_CLIPPINGS_H
#define GLR_CLIPPINGS_H
#include "look_clippings.h"

void glr_clippings_init(void); /* needs a context; the caller asks glr_gl_ok */
void glr_clippings_shutdown(void);
void glr_clippings_draw(const LookClippings *look); /* with the program of clippings.glsl */
#endif
