#include "platform.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#include <SDL.h>
#include <unistd.h>

#include "sound.h"

#define WINDOW_TITLE "ascii-samurai"
#define WINDOW_MARGIN_PX 60
#define GL_MAJOR_WANTED 4
#define GL_MINOR_WANTED 3
#define GL_MAJOR_FALLBACK 3
#define GL_MINOR_FALLBACK 3
#define SWAP_VSYNC 1
#define SWAP_IMMEDIATE 0
#define S_PER_NS 1e-9
#define PAD_AXIS_FULL 32767.0f
#define DISPLAY_HZ_FALLBACK 60
#define SOUND_BLOCK_FRAMES 512 /* 11 ms; the buffers of SDL and the sound server come on top */
#define PRIME_OFFLOAD_VAR "__NV_PRIME_RENDER_OFFLOAD"
#define PRIME_VENDOR_VAR "__GLX_VENDOR_LIBRARY_NAME"

/* SDL allows one window and context per process here; they are hidden behind
 * this API */
static SDL_Window *window;
static SDL_GLContext context;
static bool fullscreen;
/* ponytail: one gamepad, the first plugged in; a second is ignored until it is plugged in
 * again after the first has gone. Player slots when there is a second player. */
static SDL_GameController *pad;
static SDL_AudioDeviceID sound_card; /* 0: none */
static PlatformHear hear_next;

/* SDL scancodes outside the three runs key_of_scancode handles; the rest are KEY_NONE */
static const uint8_t KEY_OF_SCANCODE[SDL_NUM_SCANCODES] = {
    [SDL_SCANCODE_0] = KEY_0,
    [SDL_SCANCODE_SPACE] = KEY_SPACE,
    [SDL_SCANCODE_TAB] = KEY_TAB,
    [SDL_SCANCODE_ESCAPE] = KEY_ESCAPE,
    [SDL_SCANCODE_RETURN] = KEY_ENTER,
    [SDL_SCANCODE_KP_ENTER] = KEY_KP_ENTER,
    [SDL_SCANCODE_BACKSPACE] = KEY_BACKSPACE,
    [SDL_SCANCODE_LSHIFT] = KEY_LSHIFT,
    [SDL_SCANCODE_RSHIFT] = KEY_RSHIFT,
    [SDL_SCANCODE_LCTRL] = KEY_LCTRL,
    [SDL_SCANCODE_RCTRL] = KEY_RCTRL,
    [SDL_SCANCODE_LALT] = KEY_LALT,
    [SDL_SCANCODE_RALT] = KEY_RALT,
    [SDL_SCANCODE_UP] = KEY_UP,
    [SDL_SCANCODE_DOWN] = KEY_DOWN,
    [SDL_SCANCODE_LEFT] = KEY_LEFT,
    [SDL_SCANCODE_RIGHT] = KEY_RIGHT,
    [SDL_SCANCODE_COMMA] = KEY_COMMA,
    [SDL_SCANCODE_PERIOD] = KEY_PERIOD,
    [SDL_SCANCODE_SLASH] = KEY_SLASH,
    [SDL_SCANCODE_SEMICOLON] = KEY_SEMICOLON,
    [SDL_SCANCODE_APOSTROPHE] = KEY_QUOTE,
    [SDL_SCANCODE_LEFTBRACKET] = KEY_LBRACKET,
    [SDL_SCANCODE_RIGHTBRACKET] = KEY_RBRACKET,
    [SDL_SCANCODE_MINUS] = KEY_MINUS,
    [SDL_SCANCODE_EQUALS] = KEY_EQUALS,
    [SDL_SCANCODE_BACKSLASH] = KEY_BACKSLASH,
    [SDL_SCANCODE_GRAVE] = KEY_GRAVE,
};

static const uint8_t KEY_OF_PAD_BUTTON[SDL_CONTROLLER_BUTTON_MAX] = {
    [SDL_CONTROLLER_BUTTON_A] = KEY_PAD_A,
    [SDL_CONTROLLER_BUTTON_B] = KEY_PAD_B,
    [SDL_CONTROLLER_BUTTON_X] = KEY_PAD_X,
    [SDL_CONTROLLER_BUTTON_Y] = KEY_PAD_Y,
    [SDL_CONTROLLER_BUTTON_BACK] = KEY_PAD_BACK,
    [SDL_CONTROLLER_BUTTON_START] = KEY_PAD_START,
    [SDL_CONTROLLER_BUTTON_LEFTSTICK] = KEY_PAD_LSTICK,
    [SDL_CONTROLLER_BUTTON_RIGHTSTICK] = KEY_PAD_RSTICK,
    [SDL_CONTROLLER_BUTTON_LEFTSHOULDER] = KEY_PAD_LSHOULDER,
    [SDL_CONTROLLER_BUTTON_RIGHTSHOULDER] = KEY_PAD_RSHOULDER,
    [SDL_CONTROLLER_BUTTON_DPAD_UP] = KEY_PAD_UP,
    [SDL_CONTROLLER_BUTTON_DPAD_DOWN] = KEY_PAD_DOWN,
    [SDL_CONTROLLER_BUTTON_DPAD_LEFT] = KEY_PAD_LEFT,
    [SDL_CONTROLLER_BUTTON_DPAD_RIGHT] = KEY_PAD_RIGHT,
};

static void fill_sound(void *listener, Uint8 *bytes, int byte_count);
static SDL_Rect window_rect(PlatformConfig config);
static Uint32 window_flags(WindowMode mode);
static SDL_GLContext make_context(int major, int minor);
static void feed_event(InputState *input, const SDL_Event *e);
static void feed_pad_axis(InputState *input, const SDL_ControllerAxisEvent *e);
static void open_pad(Sint32 device_index);
static void close_pad(InputState *input, Sint32 instance_id);
static Key key_of_scancode(SDL_Scancode code);
static Key key_of_pad_button(Uint8 button);
static bool open_window_and_context(PlatformConfig config);
static bool prime_offload_requested(void);

void platform_prefer_nvidia(const char *driver_file) {
    if (getenv(PRIME_OFFLOAD_VAR) || getenv(PRIME_VENDOR_VAR) || access(driver_file, F_OK) != 0) {
        return;
    }
    setenv(PRIME_OFFLOAD_VAR, "1", 1);
    setenv(PRIME_VENDOR_VAR, "nvidia", 1);
}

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
    if (SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER) != 0) {
        fprintf(stderr, "SDL gamepad support: %s; keyboard only\n", SDL_GetError());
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
    if (SDL_GL_SetSwapInterval(config.mode == WINDOW_HIDDEN || getenv("NOVSYNC") ? SWAP_IMMEDIATE : SWAP_VSYNC) != 0) {
        fprintf(stderr, "SDL swap interval: %s (continuing without vsync control)\n",
                SDL_GetError());
    }
    fullscreen = config.mode == WINDOW_FULLSCREEN;
    return true;
}

static bool prime_offload_requested(void) {
    const char *offload = getenv(PRIME_OFFLOAD_VAR);
    return offload && strcmp(offload, "0") != 0;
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

void platform_poll(InputState *input) {
    input_begin_frame(input);
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        feed_event(input, &e);
    }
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

/* a switch that fails is reported once and not tried again every frame */
void platform_set_fullscreen(bool want) {
    if (want == fullscreen) {
        return;
    }
    fullscreen = want;
    if (SDL_SetWindowFullscreen(window, want ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0) != 0) {
        fprintf(stderr, "SDL fullscreen: %s\n", SDL_GetError());
    }
}

void platform_show_pointer(bool want) {
    SDL_ShowCursor(want ? SDL_ENABLE : SDL_DISABLE);
}

bool platform_has_focus(void) {
    return (SDL_GetWindowFlags(window) & SDL_WINDOW_INPUT_FOCUS) != 0;
}

void platform_open_sound(PlatformHear hear, void *listener) {
    const SDL_AudioSpec wanted = { .freq = SOUND_HZ,
                                   .format = AUDIO_F32SYS,
                                   .channels = SOUND_CHANNELS,
                                   .samples = SOUND_BLOCK_FRAMES,
                                   .callback = fill_sound,
                                   .userdata = listener };
    hear_next = hear;
    if (SDL_InitSubSystem(SDL_INIT_AUDIO) == 0) {
        sound_card = SDL_OpenAudioDevice(NULL, 0, &wanted, NULL, 0);
    }
    if (!sound_card) {
        fprintf(stderr, "SDL sound: %s; the game goes on without\n", SDL_GetError());
        return;
    }
    SDL_PauseAudioDevice(sound_card, 0);
}

static void fill_sound(void *listener, Uint8 *bytes, int byte_count) {
    hear_next(listener, (float *)(void *)bytes, byte_count / (int)(SOUND_CHANNELS * sizeof(float)));
}

void platform_close(void) {
    if (sound_card) {
        SDL_CloseAudioDevice(sound_card);
        sound_card = 0;
    }
    if (pad) {
        SDL_GameControllerClose(pad);
        pad = NULL;
    }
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
    return (double)ts.tv_sec + (double)ts.tv_nsec * S_PER_NS;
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

static void feed_event(InputState *input, const SDL_Event *e) {
    switch (e->type) {
    case SDL_QUIT: input_tap(input, ACT_QUIT); break;
    case SDL_KEYDOWN: input_key_down(input, key_of_scancode(e->key.keysym.scancode)); break;
    case SDL_KEYUP: input_key_up(input, key_of_scancode(e->key.keysym.scancode)); break;
    case SDL_CONTROLLERBUTTONDOWN:
        input_key_down(input, key_of_pad_button(e->cbutton.button));
        break;
    case SDL_CONTROLLERBUTTONUP: input_key_up(input, key_of_pad_button(e->cbutton.button)); break;
    case SDL_MOUSEWHEEL: input_wheel(input, (float)e->wheel.y); break;
    case SDL_CONTROLLERAXISMOTION: feed_pad_axis(input, &e->caxis); break;
    case SDL_CONTROLLERDEVICEADDED: open_pad(e->cdevice.which); break;
    case SDL_CONTROLLERDEVICEREMOVED: close_pad(input, e->cdevice.which); break;
    default: break;
    }
}

static void feed_pad_axis(InputState *input, const SDL_ControllerAxisEvent *e) {
    float value = fmaxf((float)e->value / PAD_AXIS_FULL, -1.0f);
    switch (e->axis) {
    case SDL_CONTROLLER_AXIS_LEFTX: input_pad_axis(input, PAD_AXIS_MOVE_EAST, value); break;
    case SDL_CONTROLLER_AXIS_LEFTY: /* SDL: pulled towards the player is positive */
        input_pad_axis(input, PAD_AXIS_MOVE_NORTH, -value);
        break;
    case SDL_CONTROLLER_AXIS_TRIGGERLEFT: input_pad_axis(input, PAD_AXIS_LTRIGGER, value); break;
    case SDL_CONTROLLER_AXIS_TRIGGERRIGHT: input_pad_axis(input, PAD_AXIS_RTRIGGER, value); break;
    default: break; /* the right stick has no use yet */
    }
}

static void open_pad(Sint32 device_index) {
    if (pad) {
        return;
    }
    pad = SDL_GameControllerOpen(device_index);
    if (!pad) {
        fprintf(stderr, "SDL gamepad %d: %s\n", device_index, SDL_GetError());
    }
}

static void close_pad(InputState *input, Sint32 instance_id) {
    if (!pad || SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(pad)) != instance_id) {
        return;
    }
    SDL_GameControllerClose(pad);
    pad = NULL;
    input_pad_disconnect(input);
}

/* SDL scancodes are USB HID usage ids, in which the letters, the digits 1 to 9 and F1 to
 * F12 are each one unbroken run, in the order of our Key values */
static Key key_of_scancode(SDL_Scancode code) {
    if (code >= SDL_SCANCODE_A && code <= SDL_SCANCODE_Z) {
        return (Key)(KEY_A + (code - SDL_SCANCODE_A));
    }
    if (code >= SDL_SCANCODE_1 && code <= SDL_SCANCODE_9) {
        return (Key)(KEY_1 + (code - SDL_SCANCODE_1));
    }
    if (code >= SDL_SCANCODE_F1 && code <= SDL_SCANCODE_F12) {
        return (Key)(KEY_F1 + (code - SDL_SCANCODE_F1));
    }
    return code < SDL_NUM_SCANCODES ? (Key)KEY_OF_SCANCODE[code] : KEY_NONE;
}

static Key key_of_pad_button(Uint8 button) {
    return button < SDL_CONTROLLER_BUTTON_MAX ? (Key)KEY_OF_PAD_BUTTON[button] : KEY_NONE;
}
