/* platform: the SDL boundary. The window with its GL core context, the GL
 * function loader for glr, the sound card, the clock, and keyboard + gamepad events translated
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

/* asks for the next `frames` samples of both ears; on a thread of its own: it must not wait */
typedef void (*PlatformHear)(void *listener, float *out_stereo, int32_t frames);

/* there while the NVIDIA driver is loaded */
#define PLATFORM_NVIDIA_DRIVER "/proc/driver/nvidia/version"

/* Before platform_open: asks for the NVIDIA card of a laptop with two, if its driver is there and
 * the player's environment does not choose a card itself (__NV_PRIME_RENDER_OFFLOAD=0: the
 * integrated one). */
void platform_prefer_nvidia(const char *driver_file);
MUST_CHECK bool platform_open(PlatformConfig config); /* GL 4.3 core, or 3.3 with a warning */
void *platform_gl_proc(const char *name);
void platform_poll(InputState *input); /* begins an input frame, then feeds it the event queue */
int32_t platform_display_hz(void);     /* refresh rate of the window's display */
void platform_drawable_size(int32_t *out_w, int32_t *out_h);
void platform_swap(void);
void platform_set_fullscreen(bool want); /* no change: nothing happens */
void platform_show_pointer(bool want);   /* over the window */
bool platform_has_focus(void);           /* the keys go to the window */
/* Samples go to the sound card from now on until platform_close; `listener` must live as long.
 * Where there is none that says so on stderr, and the game stays silent. */
void platform_open_sound(PlatformHear hear, void *listener);
void platform_close(void);
double platform_seconds(void);
#endif
