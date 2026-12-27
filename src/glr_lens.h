/* glr_lens: depth of field. The finished picture as a lens at f/1.4 shows it: sharp where the focus
 * is, and the more out of focus the nearer the camera stands to it. */
#ifndef GLR_LENS_H
#define GLR_LENS_H
#include <stdbool.h>
#include <stdint.h>

#include "glr_look.h"

bool glr_lens_init(int32_t width, int32_t height); /* of the picture */
void glr_lens_shutdown(void);
/* When it is, the picture is developed into glr_lens_input, and glr_lens_draw brings it to where it
 * goes. */
bool glr_lens_is_used(const LookScene *look);
GlrTarget glr_lens_input(void);
void glr_lens_draw(const LookScene *look, GlrTarget target); /* target stays bound */
#endif
