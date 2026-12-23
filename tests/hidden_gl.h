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

/* the renderer is sized for the grids of `out`; pair with hidden_gl_close */
static inline bool hidden_gl_open(FramebufferSize size, const ViewOut *out, AtlasPair atlases) {
    PlatformConfig platform = { size.fb_w, size.fb_h, WINDOW_HIDDEN };
    GlrConfig renderer = { .fb_w = size.fb_w,
                           .fb_h = size.fb_h,
                           .cols = out->world.cols,
                           .rows = out->world.rows,
                           .fine_cols = out->fine.cols,
                           .fine_rows = out->fine.rows,
                           .offscreen = true };
    if (!platform_open(platform)) {
        return false;
    }
    if (!glr_init(platform_gl_proc, renderer, atlases)) {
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
