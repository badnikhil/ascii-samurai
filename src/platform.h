/* platform: the SDL boundary. The window with its GL core context, the GL
 * function loader for glr, the clock, and keyboard + gamepad events translated
 * into input.h's keys. Headless simulation never touches it; picture checks
 * open it hidden. */
#ifndef PLATFORM_H
#define PLATFORM_H
#include <stdbool.h>
#include <stdint.h>

#include "grid.h"
#include "input.h"

typedef enum { WINDOW_SHOWN, WINDOW_FULLSCREEN, WINDOW_HIDDEN } WindowMode;
typedef struct {
    int32_t fb_w, fb_h;
    WindowMode mode;
} PlatformConfig;

MUST_CHECK bool platform_open(PlatformConfig config); /* GL 4.3 core, or 3.3 with a warning */
void *platform_gl_proc(const char *name);
void platform_poll(InputState *input); /* begins an input frame, then feeds it the event queue */
int32_t platform_display_hz(void);     /* refresh rate of the window's display */
void platform_drawable_size(int32_t *out_w, int32_t *out_h);
void platform_swap(void);
void platform_set_fullscreen(bool want); /* no change: nothing happens */
/* while on, the mouse turns a camera: its pointer is hidden and never meets an edge */
void platform_grab_mouse(bool want);
void platform_close(void);
double platform_seconds(void);
#endif
