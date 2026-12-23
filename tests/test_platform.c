/* The SDL side of the input: made-up SDL key events and a virtual gamepad go through the real
 * platform_poll. SDL runs on its dummy video driver, so no window and no display are needed. */
#include "selftest.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL.h>

#include "check.h"
#include "input.h"
#include "platform.h"
#include "timestep.h"

#define EPS 1e-5f
#define MESSAGE_CHARS 96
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
    { "enter", "Return" },    { "lshift", "Left Shift" }, { "rshift", "Right Shift" },
    { "lctrl", "Left Ctrl" }, { "rctrl", "Right Ctrl" },  { "lalt", "Left Alt" },
    { "ralt", "Right Alt" },  { "comma", "," },           { "period", "." },
    { "slash", "/" },         { "semicolon", ";" },       { "quote", "'" },
    { "lbracket", "[" },      { "rbracket", "]" },        { "minus", "-" },
    { "equals", "=" },        { "backslash", "\\" },      { "grave", "`" },
};

static int32_t test_every_key_name_is_that_key_in_sdl(void);
static int32_t test_unnamed_key_does_nothing(void);
static int32_t test_closing_the_window_is_one_quit_press(void);
static int32_t test_pad_buttons(void);
static int32_t test_pad_stick_directions(void);
static int32_t test_pad_trigger_runs(void);
static int32_t test_unplugging_the_pad_lets_go_and_it_can_return(void);
static bool open_sdl_without_a_window(void);
static const char *sdl_name_of(const char *our_name);
static int32_t check_key(const char *our_name);
static int32_t check_pad_button(InputState *state, SDL_Joystick *stick,
                                SDL_GameControllerButton button, Action action);
static void push_key(Uint32 type, SDL_Scancode code, Uint8 repeat);
static VirtualPad plug_in_pad(InputState *state);
static void unplug_pad(VirtualPad virtual_pad);
static Input poll_with_axis(InputState *state, SDL_Joystick *stick, SDL_GameControllerAxis axis,
                            Sint16 value);
static Input poll_and_step(InputState *state);
static InputState *default_state(void);
static bool holds_nothing(const Input *in);

int32_t test_platform_run(void) {
    int32_t failures = 0;
    if (!open_sdl_without_a_window()) {
        CHECK(false, "SDL starts on its dummy video driver");
        return failures;
    }
    failures += test_every_key_name_is_that_key_in_sdl() + test_unnamed_key_does_nothing() +
                test_closing_the_window_is_one_quit_press() + test_pad_buttons() +
                test_pad_stick_directions() + test_pad_trigger_runs() +
                test_unplugging_the_pad_lets_go_and_it_can_return();
    platform_close();
    SDL_ClearHints(); /* the GL checks need the real video driver again */
    return failures;
}

static int32_t test_every_key_name_is_that_key_in_sdl(void) {
    int32_t failures = 0;
    static const char *const NAMES[] = {
#define KEY(id, name) name,
        INPUT_KEYS(KEY)
#undef KEY
    };
    for (size_t i = 0; i < sizeof NAMES / sizeof NAMES[0]; i++) {
        if (strncmp(NAMES[i], PAD_NAME_PREFIX, strlen(PAD_NAME_PREFIX)) != 0) {
            failures += check_key(NAMES[i]);
        }
    }
    return failures;
}

static int32_t test_unnamed_key_does_nothing(void) {
    int32_t failures = 0;
    InputState *state = default_state();
    push_key(SDL_KEYDOWN, SDL_SCANCODE_KP_5, 0);
    Input in = poll_and_step(state);
    CHECK(holds_nothing(&in), "a key we have no name for does nothing");
    input_destroy(state);
    return failures;
}

static int32_t test_closing_the_window_is_one_quit_press(void) {
    int32_t failures = 0;
    InputState *state = default_state();
    SDL_Event close = { .type = SDL_QUIT };
    SDL_PushEvent(&close);
    platform_poll(state);
    CHECK(input_frame_pressed(state, ACT_QUIT), "SDL_QUIT is a quit press in its frame");
    platform_poll(state);
    CHECK(!input_frame_pressed(state, ACT_QUIT), "and not in the next one");
    input_destroy(state);
    return failures;
}

static int32_t test_pad_buttons(void) {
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
        { SDL_CONTROLLER_BUTTON_START, ACT_MENU },
        { SDL_CONTROLLER_BUTTON_BACK, ACT_VIEW },
        { SDL_CONTROLLER_BUTTON_RIGHTSTICK, ACT_ZOOM },
        { SDL_CONTROLLER_BUTTON_DPAD_UP, ACT_MOVE_NORTH },
        { SDL_CONTROLLER_BUTTON_DPAD_DOWN, ACT_MOVE_SOUTH },
        { SDL_CONTROLLER_BUTTON_DPAD_LEFT, ACT_MOVE_WEST },
        { SDL_CONTROLLER_BUTTON_DPAD_RIGHT, ACT_MOVE_EAST },
    };
    int32_t failures = 0;
    InputState *state = default_state();
    VirtualPad virtual_pad = plug_in_pad(state);
    for (size_t i = 0; i < sizeof BUTTONS / sizeof BUTTONS[0]; i++) {
        failures +=
            check_pad_button(state, virtual_pad.stick, BUTTONS[i].button, BUTTONS[i].action);
    }
    SDL_JoystickSetVirtualButton(virtual_pad.stick, SDL_CONTROLLER_BUTTON_GUIDE, SDL_PRESSED);
    Input in = poll_and_step(state);
    CHECK(holds_nothing(&in), "the guide button does nothing");
    unplug_pad(virtual_pad);
    platform_poll(state);
    input_destroy(state);
    return failures;
}

static int32_t test_pad_stick_directions(void) {
    int32_t failures = 0;
    InputState *state = default_state();
    VirtualPad virtual_pad = plug_in_pad(state);
    SDL_Joystick *stick = virtual_pad.stick;
    Vec2 right = poll_with_axis(state, stick, SDL_CONTROLLER_AXIS_LEFTX, AXIS_FULL).move;
    CHECK(fabsf(right.x - 1.0f) < EPS && right.y == 0.0f, "stick right is east");
    Vec2 left = poll_with_axis(state, stick, SDL_CONTROLLER_AXIS_LEFTX, AXIS_FULL_NEGATIVE).move;
    CHECK(fabsf(left.x + 1.0f) < EPS && left.y == 0.0f, "stick left is west, length 1");
    poll_with_axis(state, stick, SDL_CONTROLLER_AXIS_LEFTX, 0);
    Vec2 away = poll_with_axis(state, stick, SDL_CONTROLLER_AXIS_LEFTY, AXIS_FULL_NEGATIVE).move;
    CHECK(fabsf(away.y - 1.0f) < EPS && away.x == 0.0f, "stick pushed away is north");
    Vec2 rest = poll_with_axis(state, stick, SDL_CONTROLLER_AXIS_LEFTY, AXIS_INSIDE_DEADZONE).move;
    CHECK(rest.x == 0.0f && rest.y == 0.0f, "a stick that rests off centre is no move");
    Vec2 other = poll_with_axis(state, stick, SDL_CONTROLLER_AXIS_RIGHTX, AXIS_FULL).move;
    CHECK(other.x == 0.0f && other.y == 0.0f, "the right stick does not walk");
    unplug_pad(virtual_pad);
    platform_poll(state);
    input_destroy(state);
    return failures;
}

static int32_t test_pad_trigger_runs(void) {
    int32_t failures = 0;
    InputState *state = default_state();
    VirtualPad virtual_pad = plug_in_pad(state);
    Input in =
        poll_with_axis(state, virtual_pad.stick, SDL_CONTROLLER_AXIS_TRIGGERRIGHT, AXIS_FULL);
    CHECK(in.pressed[ACT_RUN], "the right trigger runs");
    unplug_pad(virtual_pad);
    platform_poll(state);
    input_destroy(state);
    return failures;
}

static int32_t test_unplugging_the_pad_lets_go_and_it_can_return(void) {
    int32_t failures = 0;
    InputState *state = default_state();
    VirtualPad virtual_pad = plug_in_pad(state);
    SDL_JoystickSetVirtualButton(virtual_pad.stick, SDL_CONTROLLER_BUTTON_A, SDL_PRESSED);
    Input held = poll_with_axis(state, virtual_pad.stick, SDL_CONTROLLER_AXIS_LEFTX, AXIS_FULL);
    CHECK(held.held[ACT_JUMP] && held.move.x > 0.9f, "button and stick are held");
    unplug_pad(virtual_pad);
    Input gone = poll_and_step(state);
    CHECK(gone.released[ACT_JUMP] && gone.move.x == 0.0f, "unplugging lets go of both");
    virtual_pad = plug_in_pad(state);
    failures += check_pad_button(state, virtual_pad.stick, SDL_CONTROLLER_BUTTON_A, ACT_JUMP);
    unplug_pad(virtual_pad);
    platform_poll(state);
    input_destroy(state);
    return failures;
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
static int32_t check_key(const char *our_name) {
    int32_t failures = 0;
    char message[MESSAGE_CHARS];
    snprintf(message, sizeof message, "key %s: down with repeats is one press, up one release",
             our_name);
    SDL_Scancode code = SDL_GetScancodeFromName(sdl_name_of(our_name));
    InputConfig config = { 0 };
    memset(config.action_of_key, ACT_COUNT, sizeof config.action_of_key);
    bool bound = input_config_parse(&config, "key_jump", our_name);
    InputState *state = input_create(&config);
    if (code == SDL_SCANCODE_UNKNOWN || !bound || !state) {
        CHECK(false, message);
        input_destroy(state);
        return failures;
    }
    push_key(SDL_KEYDOWN, code, 0);
    push_key(SDL_KEYDOWN, code, 1);
    push_key(SDL_KEYDOWN, code, 1);
    Input down = poll_and_step(state), still_down = poll_and_step(state);
    push_key(SDL_KEYUP, code, 0);
    Input up = poll_and_step(state);
    CHECK(down.pressed[ACT_JUMP] && still_down.held[ACT_JUMP] && !still_down.pressed[ACT_JUMP] &&
              up.released[ACT_JUMP],
          message);
    input_destroy(state);
    return failures;
}

static int32_t check_pad_button(InputState *state, SDL_Joystick *stick,
                                SDL_GameControllerButton button, Action action) {
    int32_t failures = 0;
    char message[MESSAGE_CHARS];
    snprintf(message, sizeof message, "pad button %s: down is a %s press, up its release",
             SDL_GameControllerGetStringForButton(button), input_action_name(action));
    SDL_JoystickSetVirtualButton(stick, button, SDL_PRESSED);
    Input down = poll_and_step(state);
    SDL_JoystickSetVirtualButton(stick, button, SDL_RELEASED);
    Input up = poll_and_step(state);
    CHECK(down.pressed[action] && up.released[action], message);
    return failures;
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

/* no test can go on without its state, so running out of memory ends the run */
static InputState *default_state(void) {
    InputConfig config;
    input_config_defaults(&config);
    InputState *state = input_create(&config);
    if (!state) {
        printf("FAIL: input_create (%s:%d)\n", __FILE__, __LINE__);
        exit(1);
    }
    return state;
}

static bool holds_nothing(const Input *in) {
    static const bool NOTHING[ACT_COUNT];
    return !memcmp(in->held, NOTHING, sizeof NOTHING) &&
           !memcmp(in->pressed, NOTHING, sizeof NOTHING);
}
