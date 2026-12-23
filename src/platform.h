/* platform: the SDL boundary. The window with its GL core context, the GL function loader for glr, the clock,
 * and keys -> Input in our own terms. Headless simulation never touches it; picture checks open it hidden. */
#ifndef PLATFORM_H
#define PLATFORM_H
#include <stdbool.h>
#include <stdint.h>

#include "grid.h"
#include "vec.h"

typedef enum {
    ACT_PRIMARY, ACT_SECONDARY, ACT_VIEW, ACT_ZOOM, ACT_DEBUG, ACT_SCREENSHOT, ACT_FULLSCREEN, ACT_QUIT,
    ACT_COUNT
} Action;

typedef struct {
    Vec2 move;                          /* -1..1 each: east, north */
    bool run;                           /* held */
    bool pressed[ACT_COUNT];            /* true on the frame the key went down */
} Input;

typedef enum { WINDOW_SHOWN, WINDOW_FULLSCREEN, WINDOW_HIDDEN } WindowMode;
typedef struct { int32_t fb_w, fb_h; WindowMode mode; } PlatformConfig;

MUST_CHECK bool platform_open(PlatformConfig config);      /* GL 4.3 core, or 3.3 with a warning */
void *platform_gl_proc(const char *name);
void platform_poll(Input *in);                             /* clears `pressed`, then reads the event queue */
void platform_drawable_size(int32_t *out_w, int32_t *out_h);
void platform_swap(void);
void platform_toggle_fullscreen(void);
void platform_close(void);
double platform_seconds(void);
#endif
