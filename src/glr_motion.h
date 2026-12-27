/* glr_motion: motion blur. What crosses the picture fast draws a streak as long as its way while
 * the shutter of a film camera is open; what is slow stays sharp, and so does her face. */
#ifndef GLR_MOTION_H
#define GLR_MOTION_H
#include <stdbool.h>
#include <stdint.h>

#include "glr_look.h"
#include "glr_people.h"

bool glr_motion_init(int32_t width, int32_t height); /* of the picture */
void glr_motion_shutdown(void);
/* Once a picture: it remembers where the camera was. When true, the picture is developed into
 * glr_motion_input and glr_motion_draw brings it to where it goes. */
bool glr_motion_begin(const LookScene *look);
GlrTarget glr_motion_input(void);
void glr_motion_draw(const LookScene *look, const GlrPeople *people, GlrTarget target);
#endif
