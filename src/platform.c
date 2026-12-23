#include "platform.h"

#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#include <SDL.h>

#define WINDOW_TITLE "ascii-samurai"
#define WINDOW_MARGIN_PX 60
#define GL_MAJOR_WANTED 4
#define GL_MINOR_WANTED 3
#define GL_MAJOR_FALLBACK 3
#define GL_MINOR_FALLBACK 3
#define SWAP_VSYNC 1
#define SWAP_IMMEDIATE 0
#define NS_PER_S 1e-9
#define DISPLAY_HZ_FALLBACK 60
#define PRIME_OFFLOAD_VAR "__NV_PRIME_RENDER_OFFLOAD"
#define PRIME_VENDOR_VAR "__GLX_VENDOR_LIBRARY_NAME"

/* SDL allows one window and context per process here; they are hidden behind
 * this API */
static SDL_Window *window;
static SDL_GLContext context;
static bool fullscreen;

static SDL_Rect window_rect(PlatformConfig config);
static Uint32 window_flags(WindowMode mode);
static SDL_GLContext make_context(int major, int minor);
static bool open_window_and_context(PlatformConfig config);
static bool prime_offload_requested(void);
static Action action_of(SDL_Keycode key);
static float axis(const Uint8 *keys, SDL_Scancode plus_a, SDL_Scancode plus_b, SDL_Scancode minus_a,
                  SDL_Scancode minus_b);

/* with the NVIDIA PRIME offload variables set, a failed context falls back to the integrated GPU
 * once */
bool platform_open(PlatformConfig config) {
    if (open_window_and_context(config)) {
        return true;
    }
    if (!prime_offload_requested()) {
        return false;
    }
    fprintf(stderr,
            "warning: no GL context on the NVIDIA GPU, falling back to the integrated GPU\n");
    unsetenv(PRIME_OFFLOAD_VAR);
    unsetenv(PRIME_VENDOR_VAR);
    return open_window_and_context(config);
}

static bool open_window_and_context(PlatformConfig config) {
    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        fprintf(stderr, "SDL init: %s\n", SDL_GetError());
        return false;
    }
    SDL_Rect r = window_rect(config);
    window = SDL_CreateWindow(WINDOW_TITLE, r.x, r.y, r.w, r.h, window_flags(config.mode));
    if (!window) {
        fprintf(stderr, "SDL window: %s\n", SDL_GetError());
        platform_close();
        return false;
    }
    context = make_context(GL_MAJOR_WANTED, GL_MINOR_WANTED);
    if (!context) {
        fprintf(stderr, "GL %d.%d unavailable (%s); trying %d.%d, compute shaders will be off\n",
                GL_MAJOR_WANTED, GL_MINOR_WANTED, SDL_GetError(), GL_MAJOR_FALLBACK,
                GL_MINOR_FALLBACK);
        context = make_context(GL_MAJOR_FALLBACK, GL_MINOR_FALLBACK);
    }
    if (!context) {
        fprintf(stderr, "GL context: %s\n", SDL_GetError());
        platform_close();
        return false;
    }
    if (SDL_GL_SetSwapInterval(config.mode == WINDOW_HIDDEN ? SWAP_IMMEDIATE : SWAP_VSYNC) != 0) {
        fprintf(stderr, "SDL swap interval: %s (continuing without vsync control)\n",
                SDL_GetError());
    }
    fullscreen = config.mode == WINDOW_FULLSCREEN;
    return true;
}

static bool prime_offload_requested(void) {
    return getenv(PRIME_OFFLOAD_VAR) != NULL;
}

int32_t platform_display_hz(void) {
    SDL_DisplayMode mode;
    int display = SDL_GetWindowDisplayIndex(window);
    if (display < 0 || SDL_GetCurrentDisplayMode(display, &mode) != 0 || mode.refresh_rate <= 0) {
        return DISPLAY_HZ_FALLBACK;
    }
    return mode.refresh_rate;
}

void *platform_gl_proc(const char *name) {
    return SDL_GL_GetProcAddress(name);
}

void platform_poll(Input *in) {
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        if (e.type == SDL_QUIT) {
            in->pressed[ACT_QUIT] = true;
        } else if (e.type == SDL_KEYDOWN && !e.key.repeat) {
            Action a = action_of(e.key.keysym.sym);
            if (a != ACT_COUNT) {
                in->pressed[a] = true;
            }
            if (e.key.keysym.sym == SDLK_SPACE) { /* jumps in the game, selects in the menu */
                in->pressed[ACT_MENU_SELECT] = true;
            }
        }
    }
    const Uint8 *keys = SDL_GetKeyboardState(NULL);
    in->move.x = axis(keys, SDL_SCANCODE_D, SDL_SCANCODE_RIGHT, SDL_SCANCODE_A, SDL_SCANCODE_LEFT);
    in->move.y = axis(keys, SDL_SCANCODE_W, SDL_SCANCODE_UP, SDL_SCANCODE_S,
                      SDL_SCANCODE_DOWN); /* w = north */
    in->run = keys[SDL_SCANCODE_LSHIFT] || keys[SDL_SCANCODE_RSHIFT];
}

void platform_drawable_size(int32_t *out_w, int32_t *out_h) {
    int w, h;
    SDL_GL_GetDrawableSize(window, &w, &h);
    *out_w = w;
    *out_h = h;
}

void platform_swap(void) {
    SDL_GL_SwapWindow(window);
}

void platform_toggle_fullscreen(void) {
    bool want = !fullscreen;
    if (SDL_SetWindowFullscreen(window, want ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0) != 0) {
        fprintf(stderr, "SDL fullscreen: %s\n", SDL_GetError());
        return;
    }
    fullscreen = want;
}

void platform_set_fullscreen(bool want) {
    if (want != fullscreen) {
        platform_toggle_fullscreen();
    }
}

void platform_close(void) {
    if (context) {
        SDL_GL_DeleteContext(context);
        context = NULL;
    }
    if (window) {
        SDL_DestroyWindow(window);
        window = NULL;
    }
    SDL_Quit();
}

double platform_seconds(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec * NS_PER_S;
}

/* a hidden window is exactly the framebuffer size; a shown one fits the usable
 * desktop at the fb aspect */
static SDL_Rect window_rect(PlatformConfig config) {
    SDL_Rect r = { SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, config.fb_w, config.fb_h };
    if (config.mode == WINDOW_HIDDEN) {
        return r;
    }
    SDL_Rect usable = { 0, 0, config.fb_w, config.fb_h };
    if (SDL_GetDisplayUsableBounds(0, &usable) != 0) {
        fprintf(stderr, "SDL display bounds: %s (using the framebuffer size)\n", SDL_GetError());
    }
    r.h = usable.h - WINDOW_MARGIN_PX;
    r.w = r.h * config.fb_w / config.fb_h;
    if (r.w > usable.w - WINDOW_MARGIN_PX) {
        r.w = usable.w - WINDOW_MARGIN_PX;
        r.h = r.w * config.fb_h / config.fb_w;
    }
    return r;
}

static Uint32 window_flags(WindowMode mode) {
    switch (mode) {
    case WINDOW_SHOWN: return SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE;
    case WINDOW_FULLSCREEN:
        return SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_FULLSCREEN_DESKTOP;
    case WINDOW_HIDDEN: return SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN;
    }
    return SDL_WINDOW_OPENGL;
}

static SDL_GLContext make_context(int major, int minor) {
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, major);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, minor);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    return SDL_GL_CreateContext(window);
}

static Action action_of(SDL_Keycode key) {
    switch (key) {
    case SDLK_j:
    case SDLK_SPACE: return ACT_PRIMARY;
    case SDLK_k: return ACT_SECONDARY;
    case SDLK_v: return ACT_VIEW;
    case SDLK_z: return ACT_ZOOM;
    case SDLK_F1: return ACT_DEBUG;
    case SDLK_F12: return ACT_SCREENSHOT;
    case SDLK_F11: return ACT_FULLSCREEN;
    case SDLK_ESCAPE: return ACT_MENU;
    case SDLK_w:
    case SDLK_UP: return ACT_MENU_UP;
    case SDLK_s:
    case SDLK_DOWN: return ACT_MENU_DOWN;
    case SDLK_a:
    case SDLK_LEFT: return ACT_MENU_LEFT;
    case SDLK_d:
    case SDLK_RIGHT: return ACT_MENU_RIGHT;
    case SDLK_RETURN:
    case SDLK_KP_ENTER: return ACT_MENU_SELECT;
    default: return ACT_COUNT;
    }
}

static float axis(const Uint8 *keys, SDL_Scancode plus_a, SDL_Scancode plus_b, SDL_Scancode minus_a,
                  SDL_Scancode minus_b) {
    int plus = keys[plus_a] || keys[plus_b], minus = keys[minus_a] || keys[minus_b];
    return (float)(plus - minus);
}
