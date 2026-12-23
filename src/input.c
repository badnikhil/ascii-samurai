#include "input.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define KEY_SETTING_PREFIX "key_"
#define DEADZONE_SETTING "pad_deadzone"
#define NO_KEYS_VALUE "none"
#define KEY_LIST_SEPARATOR ","
#define KEY_PAD_FIRST KEY_PAD_A
#define ACTION_DEFAULT_KEYS 3
#define STICK_DEADZONE_DEFAULT 0.24f /* XInput's left-stick dead zone, 7849 of 32767 */
#define STICK_DEADZONE_MAX 0.9f
#define TRIGGER_PRESS_PULL 0.6f /* apart, so a finger resting near half pull cannot chatter */
#define TRIGGER_RELEASE_PULL 0.4f
/* Two full taps. A frame at 30 Hz holds at most a tap and a half from a human hand; more
 * only arrive across a stall, and replaying those for seconds afterwards would be worse
 * than merging them. */
#define MAX_PENDING_EDGES 4

typedef struct {
    const char *name;
    Key default_keys[ACTION_DEFAULT_KEYS]; /* unused slots are KEY_NONE */
} ActionRow;

/* adding an action: one enum value in input.h and its row here */
static const ActionRow ACTIONS[ACT_COUNT] = {
    [ACT_MOVE_EAST] = { "move_east", { KEY_D, KEY_RIGHT, KEY_PAD_RIGHT } },
    [ACT_MOVE_WEST] = { "move_west", { KEY_A, KEY_LEFT, KEY_PAD_LEFT } },
    [ACT_MOVE_NORTH] = { "move_north", { KEY_W, KEY_UP, KEY_PAD_UP } },
    [ACT_MOVE_SOUTH] = { "move_south", { KEY_S, KEY_DOWN, KEY_PAD_DOWN } },
    [ACT_RUN] = { "run", { KEY_LSHIFT, KEY_RSHIFT, KEY_PAD_RTRIGGER } },
    [ACT_JUMP] = { "jump", { KEY_SPACE, KEY_PAD_A } },
    [ACT_ATTACK] = { "attack", { KEY_J, KEY_PAD_X } },
    [ACT_SHEATHE] = { "sheathe", { KEY_K, KEY_PAD_Y } },
    [ACT_INTERACT] = { "interact", { KEY_E, KEY_PAD_B } },
    [ACT_THROW] = { "throw", { KEY_F, KEY_PAD_RSHOULDER } },
    [ACT_CROUCH] = { "crouch", { KEY_C, KEY_PAD_LSHOULDER } },
    [ACT_SIT] = { "sit", { KEY_X, KEY_PAD_LSTICK } },
    [ACT_MENU] = { "menu", { KEY_TAB, KEY_PAD_START } },
    [ACT_VIEW] = { "view", { KEY_V, KEY_PAD_BACK } },
    [ACT_ZOOM] = { "zoom", { KEY_Z, KEY_PAD_RSTICK } },
    [ACT_FULLSCREEN] = { "fullscreen", { KEY_F11 } },
    [ACT_QUIT] = { "quit", { KEY_ESCAPE } },
    [ACT_DEBUG_HUD] = { "debug_hud", { KEY_F1 } },
    [ACT_DEBUG_PAUSE] = { "debug_pause", { KEY_P } },
    [ACT_DEBUG_STEP] = { "debug_step", { KEY_PERIOD } },
    [ACT_DEBUG_HOUR_BACK] = { "debug_hour_back", { KEY_LBRACKET } },
    [ACT_DEBUG_HOUR_FORWARD] = { "debug_hour_forward", { KEY_RBRACKET } },
    [ACT_DEBUG_TIME_SCALE] = { "debug_time_scale", { KEY_T } },
    [ACT_DEBUG_TELEPORT_1] = { "debug_teleport_1", { KEY_F5 } },
    [ACT_DEBUG_TELEPORT_2] = { "debug_teleport_2", { KEY_F6 } },
    [ACT_DEBUG_TELEPORT_3] = { "debug_teleport_3", { KEY_F7 } },
    [ACT_DEBUG_TELEPORT_4] = { "debug_teleport_4", { KEY_F8 } },
    [ACT_DEBUG_LAYER_1] = { "debug_layer_1", { KEY_1 } },
    [ACT_DEBUG_LAYER_2] = { "debug_layer_2", { KEY_2 } },
    [ACT_DEBUG_LAYER_3] = { "debug_layer_3", { KEY_3 } },
    [ACT_DEBUG_LAYER_4] = { "debug_layer_4", { KEY_4 } },
    [ACT_DEBUG_LAYER_5] = { "debug_layer_5", { KEY_5 } },
    [ACT_DEBUG_LAYER_6] = { "debug_layer_6", { KEY_6 } },
    [ACT_DEBUG_LAYER_7] = { "debug_layer_7", { KEY_7 } },
    [ACT_DEBUG_LAYER_8] = { "debug_layer_8", { KEY_8 } },
    [ACT_DEBUG_LAYER_9] = { "debug_layer_9", { KEY_9 } },
};

static const char *const KEY_NAME[KEY_COUNT] = {
    [KEY_A] = "a",
    [KEY_B] = "b",
    [KEY_C] = "c",
    [KEY_D] = "d",
    [KEY_E] = "e",
    [KEY_F] = "f",
    [KEY_G] = "g",
    [KEY_H] = "h",
    [KEY_I] = "i",
    [KEY_J] = "j",
    [KEY_K] = "k",
    [KEY_L] = "l",
    [KEY_M] = "m",
    [KEY_N] = "n",
    [KEY_O] = "o",
    [KEY_P] = "p",
    [KEY_Q] = "q",
    [KEY_R] = "r",
    [KEY_S] = "s",
    [KEY_T] = "t",
    [KEY_U] = "u",
    [KEY_V] = "v",
    [KEY_W] = "w",
    [KEY_X] = "x",
    [KEY_Y] = "y",
    [KEY_Z] = "z",
    [KEY_0] = "0",
    [KEY_1] = "1",
    [KEY_2] = "2",
    [KEY_3] = "3",
    [KEY_4] = "4",
    [KEY_5] = "5",
    [KEY_6] = "6",
    [KEY_7] = "7",
    [KEY_8] = "8",
    [KEY_9] = "9",
    [KEY_F1] = "f1",
    [KEY_F2] = "f2",
    [KEY_F3] = "f3",
    [KEY_F4] = "f4",
    [KEY_F5] = "f5",
    [KEY_F6] = "f6",
    [KEY_F7] = "f7",
    [KEY_F8] = "f8",
    [KEY_F9] = "f9",
    [KEY_F10] = "f10",
    [KEY_F11] = "f11",
    [KEY_F12] = "f12",
    [KEY_SPACE] = "space",
    [KEY_TAB] = "tab",
    [KEY_ESCAPE] = "escape",
    [KEY_ENTER] = "enter",
    [KEY_BACKSPACE] = "backspace",
    [KEY_LSHIFT] = "lshift",
    [KEY_RSHIFT] = "rshift",
    [KEY_LCTRL] = "lctrl",
    [KEY_RCTRL] = "rctrl",
    [KEY_LALT] = "lalt",
    [KEY_RALT] = "ralt",
    [KEY_UP] = "up",
    [KEY_DOWN] = "down",
    [KEY_LEFT] = "left",
    [KEY_RIGHT] = "right",
    [KEY_COMMA] = "comma",
    [KEY_PERIOD] = "period",
    [KEY_SLASH] = "slash",
    [KEY_SEMICOLON] = "semicolon",
    [KEY_QUOTE] = "quote",
    [KEY_LBRACKET] = "lbracket",
    [KEY_RBRACKET] = "rbracket",
    [KEY_MINUS] = "minus",
    [KEY_EQUALS] = "equals",
    [KEY_BACKSLASH] = "backslash",
    [KEY_GRAVE] = "grave",
    [KEY_PAD_A] = "pad_a",
    [KEY_PAD_B] = "pad_b",
    [KEY_PAD_X] = "pad_x",
    [KEY_PAD_Y] = "pad_y",
    [KEY_PAD_BACK] = "pad_back",
    [KEY_PAD_START] = "pad_start",
    [KEY_PAD_LSTICK] = "pad_lstick",
    [KEY_PAD_RSTICK] = "pad_rstick",
    [KEY_PAD_LSHOULDER] = "pad_lshoulder",
    [KEY_PAD_RSHOULDER] = "pad_rshoulder",
    [KEY_PAD_UP] = "pad_up",
    [KEY_PAD_DOWN] = "pad_down",
    [KEY_PAD_LEFT] = "pad_left",
    [KEY_PAD_RIGHT] = "pad_right",
    [KEY_PAD_LTRIGGER] = "pad_ltrigger",
    [KEY_PAD_RTRIGGER] = "pad_rtrigger",
};

/* the key an analogue trigger is read as; KEY_NONE for the stick axes */
static const Key TRIGGER_KEY[PAD_AXIS_COUNT] = {
    [PAD_AXIS_LTRIGGER] = KEY_PAD_LTRIGGER,
    [PAD_AXIS_RTRIGGER] = KEY_PAD_RTRIGGER,
};

static const Vec2 AIM_AT_START = { 1.0f, 0.0f }; /* east: heading 0 */

struct InputState {
    InputConfig config;
    bool key_down[KEY_COUNT];
    uint8_t keys_down[ACT_COUNT];     /* bound keys down now, per action */
    uint8_t pending_edges[ACT_COUNT]; /* down / up changes no step has reported yet; they
                                         alternate, so a count is the whole queue */
    bool step_held[ACT_COUNT];        /* what the last step reported */
    bool frame_pressed[ACT_COUNT];
    float pad_axis[PAD_AXIS_COUNT];
    Vec2 aim;
    uint32_t throw_held_steps;
};

static bool parse_deadzone(InputConfig *config, const char *value);
static void unbind_action(InputConfig *config, Action action);
static void bind_default_keys(InputConfig *config, Action action);
static bool bind_key_list(InputConfig *config, Action action, const char *list);
static Key key_from_name(const char *name, size_t name_chars);
static void action_goes_down(InputState *state, Action action);
static void action_goes_up(InputState *state, Action action);
static void queue_edge(InputState *state, Action action);
static void step_action(InputState *state, Action action, Input *out);
static Vec2 move_for_step(const InputState *state, const Input *in);
static Vec2 stick_past_deadzone(const InputState *state);
static Vec2 aim_after_move(Vec2 aim, Vec2 move);
static uint32_t throw_steps_after(uint32_t held_steps, const Input *in);

void input_config_defaults(InputConfig *config) {
    for (int32_t key = 0; key < KEY_COUNT; key++) {
        config->action_of_key[key] = ACT_COUNT;
    }
    for (int32_t action = 0; action < ACT_COUNT; action++) {
        bind_default_keys(config, (Action)action);
    }
    config->stick_deadzone = STICK_DEADZONE_DEFAULT;
}

bool input_config_owns(const char *key) {
    return !strncmp(key, KEY_SETTING_PREFIX, strlen(KEY_SETTING_PREFIX)) ||
           !strncmp(key, DEADZONE_SETTING, strlen(DEADZONE_SETTING));
}

bool input_config_parse(InputConfig *config, const char *key, const char *value) {
    if (!strcmp(key, DEADZONE_SETTING)) {
        return parse_deadzone(config, value);
    }
    size_t prefix_chars = strlen(KEY_SETTING_PREFIX);
    if (strncmp(key, KEY_SETTING_PREFIX, prefix_chars) != 0) {
        return false;
    }
    Action action = input_action_from_name(key + prefix_chars);
    if (action == ACT_COUNT) {
        return false;
    }
    InputConfig rebound = *config; /* built aside: a bad list may have bound its first keys */
    unbind_action(&rebound, action);
    bool understood = !strcmp(value, NO_KEYS_VALUE) || bind_key_list(&rebound, action, value);
    if (understood) {
        *config = rebound;
    } else {
        unbind_action(config, action);
        bind_default_keys(config, action);
    }
    return understood;
}

void input_config_format_keys(const InputConfig *config, Action action, char *out,
                              size_t out_size) {
    size_t used = 0;
    for (int32_t key = 0; key < KEY_COUNT && used < out_size; key++) {
        if (config->action_of_key[key] == action && KEY_NAME[key]) {
            int written = snprintf(out + used, out_size - used, "%s%s",
                                   used ? KEY_LIST_SEPARATOR : "", KEY_NAME[key]);
            used += written > 0 ? (size_t)written : 0;
        }
    }
    if (used == 0) {
        snprintf(out, out_size, "%s", NO_KEYS_VALUE);
    }
}

const char *input_action_name(Action action) {
    return ACTIONS[action].name;
}

Action input_action_from_name(const char *name) {
    for (int32_t action = 0; action < ACT_COUNT; action++) {
        if (!strcmp(name, ACTIONS[action].name)) {
            return (Action)action;
        }
    }
    return ACT_COUNT;
}

Input input_neutral(void) {
    return (Input){ .aim = AIM_AT_START };
}

InputState *input_create(const InputConfig *config) {
    InputState *state = calloc(1, sizeof *state);
    if (!state) {
        fprintf(stderr, "input: cannot allocate the input state\n");
        return NULL;
    }
    state->config = *config;
    state->aim = AIM_AT_START;
    return state;
}

void input_destroy(InputState *state) {
    free(state);
}

void input_begin_frame(InputState *state) {
    memset(state->frame_pressed, 0, sizeof state->frame_pressed);
}

void input_key_down(InputState *state, Key key) {
    if (key == KEY_NONE || state->key_down[key]) {
        return;
    }
    state->key_down[key] = true;
    Action action = (Action)state->config.action_of_key[key];
    if (action != ACT_COUNT) {
        action_goes_down(state, action);
    }
}

void input_key_up(InputState *state, Key key) {
    if (key == KEY_NONE || !state->key_down[key]) {
        return;
    }
    state->key_down[key] = false;
    Action action = (Action)state->config.action_of_key[key];
    if (action != ACT_COUNT) {
        action_goes_up(state, action);
    }
}

void input_pad_axis(InputState *state, PadAxis axis, float value) {
    state->pad_axis[axis] = value;
    Key trigger = TRIGGER_KEY[axis];
    if (trigger == KEY_NONE) {
        return;
    }
    if (value > TRIGGER_PRESS_PULL) {
        input_key_down(state, trigger);
    } else if (value < TRIGGER_RELEASE_PULL) {
        input_key_up(state, trigger);
    }
}

void input_pad_disconnect(InputState *state) {
    for (int32_t key = KEY_PAD_FIRST; key < KEY_COUNT; key++) {
        input_key_up(state, (Key)key);
    }
    memset(state->pad_axis, 0, sizeof state->pad_axis);
}

void input_tap(InputState *state, Action action) {
    action_goes_down(state, action);
    action_goes_up(state, action);
    state->frame_pressed[action] = true; /* also when a held key hid the edge */
}

bool input_frame_pressed(const InputState *state, Action action) {
    return state->frame_pressed[action];
}

void input_take_step(InputState *state, float dt_s, Input *out) {
    for (int32_t action = 0; action < ACT_COUNT; action++) {
        step_action(state, (Action)action, out);
    }
    out->move = move_for_step(state, out);
    state->aim = aim_after_move(state->aim, out->move);
    out->aim = state->aim;
    state->throw_held_steps = throw_steps_after(state->throw_held_steps, out);
    out->throw_charge_s = (float)state->throw_held_steps * dt_s;
}

static bool parse_deadzone(InputConfig *config, const char *value) {
    char *end;
    float deadzone = strtof(value, &end);
    if (end == value || *end || !(deadzone >= 0.0f && deadzone <= STICK_DEADZONE_MAX)) {
        config->stick_deadzone = STICK_DEADZONE_DEFAULT;
        return false; /* the negated test also rejects NaN */
    }
    config->stick_deadzone = deadzone;
    return true;
}

static void unbind_action(InputConfig *config, Action action) {
    for (int32_t key = 0; key < KEY_COUNT; key++) {
        if (config->action_of_key[key] == action) {
            config->action_of_key[key] = ACT_COUNT;
        }
    }
}

static void bind_default_keys(InputConfig *config, Action action) {
    for (int32_t slot = 0; slot < ACTION_DEFAULT_KEYS; slot++) {
        Key key = ACTIONS[action].default_keys[slot];
        if (key != KEY_NONE) {
            config->action_of_key[key] = (uint8_t)action;
        }
    }
}

static bool bind_key_list(InputConfig *config, Action action, const char *list) {
    const char *name = list;
    for (;;) {
        size_t name_chars = strcspn(name, KEY_LIST_SEPARATOR);
        Key key = key_from_name(name, name_chars);
        if (key == KEY_NONE) {
            return false; /* unknown, or empty: "", "w,", ",w" */
        }
        config->action_of_key[key] = (uint8_t)action;
        if (!name[name_chars]) {
            return true;
        }
        name += name_chars + 1;
    }
}

static Key key_from_name(const char *name, size_t name_chars) {
    for (int32_t key = 0; key < KEY_COUNT; key++) {
        const char *candidate = KEY_NAME[key];
        if (candidate && strlen(candidate) == name_chars && !memcmp(candidate, name, name_chars)) {
            return (Key)key;
        }
    }
    return KEY_NONE;
}

static void action_goes_down(InputState *state, Action action) {
    if (state->keys_down[action]++ == 0) {
        state->frame_pressed[action] = true;
        queue_edge(state, action);
    }
}

static void action_goes_up(InputState *state, Action action) {
    if (--state->keys_down[action] == 0) {
        queue_edge(state, action);
    }
}

/* On a full queue the new edge cancels the newest queued one (its opposite) instead of
 * joining, so the steps still end in the state the device is in. */
static void queue_edge(InputState *state, Action action) {
    if (state->pending_edges[action] == MAX_PENDING_EDGES) {
        state->pending_edges[action]--;
    } else {
        state->pending_edges[action]++;
    }
}

static void step_action(InputState *state, Action action, Input *out) {
    bool was_held = state->step_held[action];
    bool is_held = was_held;
    if (state->pending_edges[action] > 0) {
        state->pending_edges[action]--;
        is_held = !was_held;
    }
    state->step_held[action] = is_held;
    out->held[action] = is_held;
    out->pressed[action] = is_held && !was_held;
    out->released[action] = was_held && !is_held;
}

/* keys and stick add up; whatever is longer than 1 (a key diagonal) is cut back to 1 */
static Vec2 move_for_step(const InputState *state, const Input *in) {
    Vec2 move = stick_past_deadzone(state);
    move.x += (float)(in->held[ACT_MOVE_EAST] - in->held[ACT_MOVE_WEST]);
    move.y += (float)(in->held[ACT_MOVE_NORTH] - in->held[ACT_MOVE_SOUTH]);
    float length = hypotf(move.x, move.y);
    if (length > 1.0f) {
        move.x /= length;
        move.y /= length;
    }
    return move;
}

/* radial dead zone, the rest of the travel stretched back to 0..1 */
static Vec2 stick_past_deadzone(const InputState *state) {
    Vec2 stick = { state->pad_axis[PAD_AXIS_MOVE_EAST], state->pad_axis[PAD_AXIS_MOVE_NORTH] };
    float length = hypotf(stick.x, stick.y), deadzone = state->config.stick_deadzone;
    if (length <= deadzone) {
        return (Vec2){ 0.0f, 0.0f };
    }
    float scale = fminf((length - deadzone) / (1.0f - deadzone), 1.0f) / length;
    return (Vec2){ stick.x * scale, stick.y * scale };
}

static Vec2 aim_after_move(Vec2 aim, Vec2 move) {
    float length = hypotf(move.x, move.y);
    if (length > 0.0f) {
        return (Vec2){ move.x / length, move.y / length };
    }
    return aim;
}

/* counts held steps; the count survives the release step and is zero after it */
static uint32_t throw_steps_after(uint32_t held_steps, const Input *in) {
    if (in->pressed[ACT_THROW]) {
        return 1;
    }
    if (in->held[ACT_THROW]) {
        return held_steps + 1;
    }
    return in->released[ACT_THROW] ? held_steps : 0;
}
