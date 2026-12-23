/* hidden_gl: the hidden window with the offscreen renderer, for the tests and bench lines
 * that need real GL. Nothing appears on the screen. */
#ifndef HIDDEN_GL_H
#define HIDDEN_GL_H
#include <stdlib.h>

#include "glr.h"
#include "platform.h"
#include "view.h"

typedef struct {
    int32_t fb_w, fb_h;
} FramebufferSize;

static inline bool hidden_gl_display_available(void) {
    return getenv("DISPLAY") || getenv("WAYLAND_DISPLAY");
}

/* the two view grids as glr layers, world under fine, moving together: `scroll` is in world
 * cells, and a layer's own scroll is a fraction of its own cell */
static inline GlrFrame hidden_gl_view_frame(const ViewOut *out, const Atlas *world,
                                            const Atlas *fine, Vec2 scroll) {
    GlrFrame frame = { 0 };
    Vec2 fine_scroll = { scroll.x * FINE_SCALE, scroll.y * FINE_SCALE };
    glr_frame_push(&frame, &out->world, world, scroll, false);
    glr_frame_push(&frame, &out->fine, fine, fine_scroll, false);
    return frame;
}

/* the renderer is sized for the layers of `layout`; pair with hidden_gl_close */
static inline bool hidden_gl_open(FramebufferSize size, const GlrFrame *layout) {
    PlatformConfig platform = { size.fb_w, size.fb_h, WINDOW_HIDDEN };
    GlrConfig renderer = { .fb_w = size.fb_w, .fb_h = size.fb_h, .offscreen = true };
    if (!platform_open(platform)) {
        return false;
    }
    if (!glr_init(platform_gl_proc, renderer, layout)) {
        platform_close();
        return false;
    }
    return true;
}

static inline void hidden_gl_close(void) {
    glr_shutdown();
    platform_close();
}
#endif
