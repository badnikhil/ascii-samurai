/* The SDL side of the input: made-up SDL key events and a virtual gamepad go through the real
 * platform_poll. SDL runs on its dummy video driver, so no window and no display are needed. */
#include "check.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL.h>

#include "input.h"
#include "platform.h"
#include "timestep.h"

#define EPS 1e-5f
#define OFFLOAD "__NV_PRIME_RENDER_OFFLOAD"
#define VENDOR "__GLX_VENDOR_LIBRARY_NAME"
#define PAD_NAME_PREFIX "pad_"
#define AXIS_FULL 32767 /* SDL's axis range is -32768..32767 */
#define AXIS_FULL_NEGATIVE (-32768)
#define AXIS_INSIDE_DEADZONE 3000
/* SDL's list of devices to accept, by vendor and product id. A virtual gamepad has 0 for both.
 * Meant to keep a real gamepad out of the game's one pad slot during the test; not tried with a
 * real one plugged in. */
#define ONLY_THE_VIRTUAL_PAD "0x0000/0x0000"

typedef struct {
    int device_index;
    SDL_Joystick *stick;
} VirtualPad;

/* our key names that differ from SDL's; SDL compares names without regard to case */
static const struct {
    const char *ours, *sdl;
} SDL_NAMES[] = {
    { "enter", "Return" },      { "kp_enter", "Keypad Enter" },
    { "lshift", "Left Shift" }, { "rshift", "Right Shift" },
    { "lctrl", "Left Ctrl" },   { "rctrl", "Right Ctrl" },
    { "lalt", "Left Alt" },     { "ralt", "Right Alt" },
    { "comma", "," },           { "period", "." },
    { "slash", "/" },           { "semicolon", ";" },
    { "quote", "'" },           { "lbracket", "[" },
    { "rbracket", "]" },        { "minus", "-" },
    { "equals", "=" },          { "backslash", "\\" },
    { "grave", "`" },
};

typedef struct {
    InputState *state; /* with the default keys; SDL is running */
} SdlInput;

static bool sdl_input_setup(SdlInput *fixture);
static void sdl_input_teardown(SdlInput *fixture);
static bool open_sdl_without_a_window(void);
static const char *sdl_name_of(const char *our_name);
static void check_key(const char *our_name);
static void check_pad_button(InputState *state, SDL_Joystick *stick,
                             SDL_GameControllerButton button, Action action);
static void push_key(Uint32 type, SDL_Scancode code, Uint8 repeat);
static VirtualPad plug_in_pad(InputState *state);
static void unplug_pad(VirtualPad virtual_pad);
static Input poll_with_axis(InputState *state, SDL_Joystick *stick, SDL_GameControllerAxis axis,
                            Sint16 value);
static Input poll_and_step(InputState *state);
static bool holds_nothing(const Input *in);
static char *copy_of_env(const char *name);
static void set_env(const char *name, const char *value);
static bool env_is(const char *name, const char *value);

FIXTURE(SdlInput, sdl_input_setup, sdl_input_teardown)

/* a file that is there stands for the driver */
TEST(nvidia_card_is_taken_unless_it_is_missing_or_the_player_chose) {
    static const struct {
        const char *driver, *offload, *vendor; /* before */
        const char *offload_after, *vendor_after;
    } CASES[] = {
        { "/", NULL, NULL, "1", "nvidia" },
        { "/no/such/driver", NULL, NULL, NULL, NULL },
        { "/", "0", NULL, "0", NULL },
        { "/", NULL, "mesa", NULL, "mesa" },
    };
    char *const was[] = { copy_of_env(OFFLOAD), copy_of_env(VENDOR) };
    for (int32_t i = 0; i < 4; i++) {
        set_env(OFFLOAD, CASES[i].offload);
        set_env(VENDOR, CASES[i].vendor);
        platform_prefer_nvidia(CASES[i].driver);
        CHECK(env_is(OFFLOAD, CASES[i].offload_after));
        CHECK(env_is(VENDOR, CASES[i].vendor_after));
    }
    set_env(OFFLOAD, was[0]);
    set_env(VENDOR, was[1]);
    free(was[0]);
    free(was[1]);
}

TEST_F(SdlInput, every_key_name_is_that_key_in_sdl) {
    (void)fixture; /* each key needs a state of its own; the fixture runs SDL */
    static const char *const NAMES[] = {
#define KEY(id, name) name,
        INPUT_KEYS(KEY)
#undef KEY
    };
    for (size_t i = 0; i < sizeof NAMES / sizeof NAMES[0]; i++) {
        if (strncmp(NAMES[i], PAD_NAME_PREFIX, strlen(PAD_NAME_PREFIX)) != 0) {
            check_key(NAMES[i]);
        }
    }
}

TEST_F(SdlInput, unnamed_key_does_nothing) {
    InputState *state = fixture->state;
    push_key(SDL_KEYDOWN, SDL_SCANCODE_KP_5, 0);
    Input in = poll_and_step(state);
    CHECK(holds_nothing(&in));
}

TEST_F(SdlInput, closing_the_window_is_one_quit_press) {
    InputState *state = fixture->state;
    SDL_Event close = { .type = SDL_QUIT };
    SDL_PushEvent(&close);
    platform_poll(state);
    CHECK(input_frame_pressed(state, ACT_QUIT));
    platform_poll(state);
    CHECK(!input_frame_pressed(state, ACT_QUIT));
}

TEST_F(SdlInput, pad_buttons) {
    static const struct {
        SDL_GameControllerButton button;
        Action action;
    } BUTTONS[] = {
        { SDL_CONTROLLER_BUTTON_A, ACT_JUMP },
        { SDL_CONTROLLER_BUTTON_X, ACT_ATTACK },
        { SDL_CONTROLLER_BUTTON_Y, ACT_SHEATHE },
        { SDL_CONTROLLER_BUTTON_B, ACT_INTERACT },
        { SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, ACT_THROW },
        { SDL_CONTROLLER_BUTTON_LEFTSHOULDER, ACT_CROUCH },
        { SDL_CONTROLLER_BUTTON_LEFTSTICK, ACT_SIT },
        { SDL_CONTROLLER_BUTTON_START, ACT_PAUSE },
        { SDL_CONTROLLER_BUTTON_BACK, ACT_VIEW },
        { SDL_CONTROLLER_BUTTON_RIGHTSTICK, ACT_ZOOM },
        { SDL_CONTROLLER_BUTTON_DPAD_UP, ACT_MOVE_NORTH },
        { SDL_CONTROLLER_BUTTON_DPAD_DOWN, ACT_MOVE_SOUTH },
        { SDL_CONTROLLER_BUTTON_DPAD_LEFT, ACT_MOVE_WEST },
        { SDL_CONTROLLER_BUTTON_DPAD_RIGHT, ACT_MOVE_EAST },
    };
    InputState *state = fixture->state;
    VirtualPad virtual_pad = plug_in_pad(state);
    for (size_t i = 0; i < sizeof BUTTONS / sizeof BUTTONS[0]; i++) {
        check_pad_button(state, virtual_pad.stick, BUTTONS[i].button, BUTTONS[i].action);
    }
    SDL_JoystickSetVirtualButton(virtual_pad.stick, SDL_CONTROLLER_BUTTON_GUIDE, SDL_PRESSED);
    Input in = poll_and_step(state);
    CHECK(holds_nothing(&in));
    unplug_pad(virtual_pad);
    platform_poll(state);
}

TEST_F(SdlInput, pad_stick_directions) {
    InputState *state = fixture->state;
    VirtualPad virtual_pad = plug_in_pad(state);
    SDL_Joystick *stick = virtual_pad.stick;
    Vec2 right = poll_with_axis(state, stick, SDL_CONTROLLER_AXIS_LEFTX, AXIS_FULL).move;
    CHECK_NEAR(right.x, 1.0f, EPS);
    CHECK_NEAR(right.y, 0.0f, 0.0);
    Vec2 left = poll_with_axis(state, stick, SDL_CONTROLLER_AXIS_LEFTX, AXIS_FULL_NEGATIVE).move;
    CHECK_NEAR(left.x, -1.0f, EPS);
    CHECK_NEAR(left.y, 0.0f, 0.0);
    poll_with_axis(state, stick, SDL_CONTROLLER_AXIS_LEFTX, 0);
    Vec2 away = poll_with_axis(state, stick, SDL_CONTROLLER_AXIS_LEFTY, AXIS_FULL_NEGATIVE).move;
    CHECK_NEAR(away.y, 1.0f, EPS);
    CHECK_NEAR(away.x, 0.0f, 0.0);
    Vec2 rest = poll_with_axis(state, stick, SDL_CONTROLLER_AXIS_LEFTY, AXIS_INSIDE_DEADZONE).move;
    CHECK_NEAR(rest.x, 0.0f, 0.0);
    CHECK_NEAR(rest.y, 0.0f, 0.0);
    Vec2 other = poll_with_axis(state, stick, SDL_CONTROLLER_AXIS_RIGHTX, AXIS_FULL).move;
    CHECK_NEAR(other.x, 0.0f, 0.0);
    CHECK_NEAR(other.y, 0.0f, 0.0);
    unplug_pad(virtual_pad);
    platform_poll(state);
}

TEST_F(SdlInput, pad_trigger_runs) {
    InputState *state = fixture->state;
    VirtualPad virtual_pad = plug_in_pad(state);
    Input in =
        poll_with_axis(state, virtual_pad.stick, SDL_CONTROLLER_AXIS_TRIGGERRIGHT, AXIS_FULL);
    CHECK(in.pressed[ACT_RUN]);
    unplug_pad(virtual_pad);
    platform_poll(state);
}

TEST_F(SdlInput, unplugging_the_pad_lets_go_and_it_can_return) {
    InputState *state = fixture->state;
    VirtualPad virtual_pad = plug_in_pad(state);
    SDL_JoystickSetVirtualButton(virtual_pad.stick, SDL_CONTROLLER_BUTTON_A, SDL_PRESSED);
    Input held = poll_with_axis(state, virtual_pad.stick, SDL_CONTROLLER_AXIS_LEFTX, AXIS_FULL);
    CHECK(held.held[ACT_JUMP]);
    CHECK(held.move.x > 0.9f);
    unplug_pad(virtual_pad);
    Input gone = poll_and_step(state);
    CHECK(gone.released[ACT_JUMP]);
    CHECK_NEAR(gone.move.x, 0.0f, 0.0);
    virtual_pad = plug_in_pad(state);
    check_pad_button(state, virtual_pad.stick, SDL_CONTROLLER_BUTTON_A, ACT_JUMP);
    unplug_pad(virtual_pad);
    platform_poll(state);
}

/* On a real unplug SDL first sends the releases itself, which would hide a platform that does
 * not. Here the removal arrives alone, with the button and the stick still down. */
TEST_F(SdlInput, a_removal_without_releases_lets_go_of_the_pad) {
    InputState *state = fixture->state;
    VirtualPad virtual_pad = plug_in_pad(state);
    REQUIRE(virtual_pad.stick != NULL);
    SDL_JoystickSetVirtualButton(virtual_pad.stick, SDL_CONTROLLER_BUTTON_A, SDL_PRESSED);
    Input held = poll_with_axis(state, virtual_pad.stick, SDL_CONTROLLER_AXIS_LEFTX, AXIS_FULL);
    CHECK(held.held[ACT_JUMP]);
    CHECK(held.move.x > 0.9f);
    SDL_Event removed = { .type = SDL_CONTROLLERDEVICEREMOVED };
    removed.cdevice.which = SDL_JoystickInstanceID(virtual_pad.stick);
    SDL_PushEvent(&removed);
    Input gone = poll_and_step(state);
    CHECK(gone.released[ACT_JUMP]);
    CHECK_NEAR(gone.move.x, 0.0f, 0.0);
    unplug_pad(virtual_pad);
}

static bool sdl_input_setup(SdlInput *fixture) {
    InputConfig config;
    input_config_defaults(&config);
    fixture->state = input_create(&config);
    return fixture->state && open_sdl_without_a_window();
}

static void sdl_input_teardown(SdlInput *fixture) {
    input_destroy(fixture->state);
    platform_close();
    SDL_ClearHints(); /* the picture tests need the real video driver */
}

static bool open_sdl_without_a_window(void) {
    SDL_SetHintWithPriority(SDL_HINT_VIDEODRIVER, "dummy", SDL_HINT_OVERRIDE);
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    SDL_SetHint(SDL_HINT_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT, ONLY_THE_VIRTUAL_PAD);
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER) != 0) {
        fprintf(stderr, "SDL init: %s\n", SDL_GetError());
        return false;
    }
    return !strcmp(SDL_GetCurrentVideoDriver(), "dummy");
}

static const char *sdl_name_of(const char *our_name) {
    for (size_t i = 0; i < sizeof SDL_NAMES / sizeof SDL_NAMES[0]; i++) {
        if (!strcmp(our_name, SDL_NAMES[i].ours)) {
            return SDL_NAMES[i].sdl;
        }
    }
    return our_name;
}

/* jump bound to this key alone: SDL's events for the key of that name must then jump */
static void check_key(const char *our_name) {
    SDL_Scancode code = SDL_GetScancodeFromName(sdl_name_of(our_name));
    InputConfig config = { 0 };
    memset(config.action_of_key, ACT_COUNT, sizeof config.action_of_key);
    bool bound = input_config_parse(&config, "key_jump", our_name);
    InputState *state = input_create(&config);
    if (!CHECK(code != SDL_SCANCODE_UNKNOWN) || !CHECK(bound) || !CHECK(state != NULL)) {
        printf("      key %s\n", our_name);
        input_destroy(state);
        return;
    }
    push_key(SDL_KEYDOWN, code, 0);
    push_key(SDL_KEYDOWN, code, 1);
    push_key(SDL_KEYDOWN, code, 1);
    Input down = poll_and_step(state), still_down = poll_and_step(state);
    push_key(SDL_KEYUP, code, 0);
    Input up = poll_and_step(state);
    bool one_press = down.pressed[ACT_JUMP] && still_down.held[ACT_JUMP] &&
                     !still_down.pressed[ACT_JUMP] && up.released[ACT_JUMP];
    if (!CHECK(one_press)) {
        printf("      key %s\n", our_name);
    }
    input_destroy(state);
}

static void check_pad_button(InputState *state, SDL_Joystick *stick,
                             SDL_GameControllerButton button, Action action) {
    SDL_JoystickSetVirtualButton(stick, button, SDL_PRESSED);
    Input down = poll_and_step(state);
    SDL_JoystickSetVirtualButton(stick, button, SDL_RELEASED);
    Input up = poll_and_step(state);
    if (!CHECK(down.pressed[action] && up.released[action])) {
        printf("      pad button %s, action %s\n", SDL_GameControllerGetStringForButton(button),
               input_action_name(action));
    }
}

static void push_key(Uint32 type, SDL_Scancode code, Uint8 repeat) {
    SDL_Event event = { .type = type };
    event.key.keysym.scancode = code;
    event.key.keysym.sym = SDL_GetKeyFromScancode(code);
    event.key.state = type == SDL_KEYDOWN ? SDL_PRESSED : SDL_RELEASED;
    event.key.repeat = repeat;
    SDL_PushEvent(&event);
}

/* attaches a virtual gamepad and lets the platform open it; a NULL stick makes the checks that
 * use it fail */
static VirtualPad plug_in_pad(InputState *state) {
    int index = SDL_JoystickAttachVirtual(SDL_JOYSTICK_TYPE_GAMECONTROLLER, SDL_CONTROLLER_AXIS_MAX,
                                          SDL_CONTROLLER_BUTTON_MAX, 0);
    platform_poll(state);
    VirtualPad virtual_pad = { index, SDL_JoystickOpen(index) };
    if (!virtual_pad.stick) {
        fprintf(stderr, "virtual gamepad: %s\n", SDL_GetError());
    }
    return virtual_pad;
}

/* the platform hears of it at its next poll */
static void unplug_pad(VirtualPad virtual_pad) {
    if (virtual_pad.stick) {
        SDL_JoystickClose(virtual_pad.stick);
    }
    SDL_JoystickDetachVirtual(virtual_pad.device_index);
}

static Input poll_with_axis(InputState *state, SDL_Joystick *stick, SDL_GameControllerAxis axis,
                            Sint16 value) {
    SDL_JoystickSetVirtualAxis(stick, axis, value);
    return poll_and_step(state);
}

static Input poll_and_step(InputState *state) {
    Input in;
    platform_poll(state);
    input_take_step(state, SIM_DT_S, &in);
    return in;
}

static bool holds_nothing(const Input *in) {
    static const bool NOTHING[ACT_COUNT];
    return !memcmp(in->held, NOTHING, sizeof NOTHING) &&
           !memcmp(in->pressed, NOTHING, sizeof NOTHING);
}

/* NULL when it is not set */
static char *copy_of_env(const char *name) {
    const char *value = getenv(name);
    return value ? strdup(value) : NULL;
}

static void set_env(const char *name, const char *value) {
    if (value) {
        setenv(name, value, 1);
    } else {
        unsetenv(name);
    }
}

static bool env_is(const char *name, const char *value) {
    const char *is = getenv(name);
    return is && value ? strcmp(is, value) == 0 : is == value;
}
