/* platform: the SDL boundary. The window with its GL core context, the GL
 * function loader for glr, the clock, and keys -> Input in our own terms.
 * Headless simulation never touches it; picture checks open it hidden. */
#ifndef PLATFORM_H
#define PLATFORM_H
#include <stdbool.h>
#include <stdint.h>

#include "grid.h"
#include "vec.h"

typedef enum {
    ACT_PRIMARY,
    ACT_SECONDARY,
    ACT_VIEW,
    ACT_ZOOM,
    ACT_DEBUG,
    ACT_SCREENSHOT,
    ACT_FULLSCREEN,
    ACT_QUIT, /* the window was closed */
    ACT_MENU, /* Esc: open the pause menu, or go back one level in it */
    ACT_MENU_UP,
    ACT_MENU_DOWN,
    ACT_MENU_LEFT,
    ACT_MENU_RIGHT,
    ACT_MENU_SELECT,
    ACT_COUNT
} Action;

typedef struct {
    Vec2 move;               /* -1..1 each: east, north */
    bool run;                /* held */
    bool pressed[ACT_COUNT]; /* latched on key-down until a consumer clears it (input_consume_*) */
} Input;

/* edges are latched by platform_poll and cleared only here, so a display frame that runs no sim
 * step (144 Hz display, 60 Hz sim) never loses a tap */
static inline void input_consume_sim(Input *in) {
    in->pressed[ACT_PRIMARY] = false;
    in->pressed[ACT_SECONDARY] = false;
    in->pressed[ACT_VIEW] = false;
    in->pressed[ACT_ZOOM] = false;
}

static inline void input_consume_app(Input *in) {
    in->pressed[ACT_DEBUG] = false;
    in->pressed[ACT_SCREENSHOT] = false;
    in->pressed[ACT_FULLSCREEN] = false;
}

/* every display frame, after the pause menu has looked at them: a walk key pressed while the
 * menu is closed must not move its cursor when it opens later */
static inline void input_consume_menu(Input *in) {
    for (int32_t a = ACT_MENU; a <= ACT_MENU_SELECT; a++) {
        in->pressed[a] = false;
    }
}

typedef enum { WINDOW_SHOWN, WINDOW_FULLSCREEN, WINDOW_HIDDEN } WindowMode;
typedef struct {
    int32_t fb_w, fb_h;
    WindowMode mode;
} PlatformConfig;

MUST_CHECK bool platform_open(PlatformConfig config); /* GL 4.3 core, or 3.3 with a warning */
void *platform_gl_proc(const char *name);
void platform_poll(Input *in);     /* ORs new key-down edges into `pressed` */
int32_t platform_display_hz(void); /* refresh rate of the window's display */
void platform_drawable_size(int32_t *out_w, int32_t *out_h);
void platform_swap(void);
void platform_toggle_fullscreen(void);
void platform_set_fullscreen(bool want);
void platform_close(void);
double platform_seconds(void);
#endif
