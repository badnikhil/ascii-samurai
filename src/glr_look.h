/* glr_look: draws a LookScene: shadow maps, the land, the sea, her and all solid things with their
 * sheets of letters, the blades of grass, the glow, and the HUD's text on top. The shaders are in
 * assets/look. */
#ifndef GLR_LOOK_H
#define GLR_LOOK_H
#include <stdbool.h>
#include <stdint.h>

#include "glr.h"
#include "look_scene.h"

typedef struct { /* where the finished picture goes */
    uint32_t framebuffer;
    float x, y, w, h; /* pixels there, from its lower left corner */
} GlrTarget;

/* The GL context of glr_init must be current. False with a message: nothing is held. */
MUST_CHECK bool glr_look_init(int32_t width, int32_t height, int32_t text_cols, int32_t text_rows);
void glr_look_draw(const LookScene *look, const GlrLayer *text, GlrTarget target);
void glr_look_shutdown(void); /* safe without glr_look_init */
#endif
