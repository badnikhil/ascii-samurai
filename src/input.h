/* input: what the player asks for, in the game's terms. A Key is one physical
 * keyboard key or gamepad button; a table binds keys to Actions and settings.cfg
 * can rebind it. The platform feeds key and stick events into an InputState at
 * display rate; the loop takes one Input from it per simulation step. However
 * the two rates line up, a key-down is `pressed` for exactly one step, and a tap
 * shorter than a step is still held for one. No SDL here: platform.c translates. */
#ifndef INPUT_H
#define INPUT_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "grid.h"
#include "vec.h"

/* named for the key's position on a US keyboard, so WASD stays put on any layout */
typedef enum {
    KEY_NONE,
    KEY_A,
    KEY_B,
    KEY_C,
    KEY_D,
    KEY_E,
    KEY_F,
    KEY_G,
    KEY_H,
    KEY_I,
    KEY_J,
    KEY_K,
    KEY_L,
    KEY_M,
    KEY_N,
    KEY_O,
    KEY_P,
    KEY_Q,
    KEY_R,
    KEY_S,
    KEY_T,
    KEY_U,
    KEY_V,
    KEY_W,
    KEY_X,
    KEY_Y,
    KEY_Z,
    KEY_0,
    KEY_1,
    KEY_2,
    KEY_3,
    KEY_4,
    KEY_5,
    KEY_6,
    KEY_7,
    KEY_8,
    KEY_9,
    KEY_F1,
    KEY_F2,
    KEY_F3,
    KEY_F4,
    KEY_F5,
    KEY_F6,
    KEY_F7,
    KEY_F8,
    KEY_F9,
    KEY_F10,
    KEY_F11,
    KEY_F12,
    KEY_SPACE,
    KEY_TAB,
    KEY_ESCAPE,
    KEY_ENTER,
    KEY_BACKSPACE,
    KEY_LSHIFT,
    KEY_RSHIFT,
    KEY_LCTRL,
    KEY_RCTRL,
    KEY_LALT,
    KEY_RALT,
    KEY_UP,
    KEY_DOWN,
    KEY_LEFT,
    KEY_RIGHT,
    KEY_COMMA,
    KEY_PERIOD,
    KEY_SLASH,
    KEY_SEMICOLON,
    KEY_QUOTE,
    KEY_LBRACKET,
    KEY_RBRACKET,
    KEY_MINUS,
    KEY_EQUALS,
    KEY_BACKSLASH,
    KEY_GRAVE,
    KEY_PAD_A, /* gamepad buttons from here to KEY_COUNT, Xbox naming */
    KEY_PAD_B,
    KEY_PAD_X,
    KEY_PAD_Y,
    KEY_PAD_BACK,
    KEY_PAD_START,
    KEY_PAD_LSTICK,
    KEY_PAD_RSTICK,
    KEY_PAD_LSHOULDER,
    KEY_PAD_RSHOULDER,
    KEY_PAD_UP,
    KEY_PAD_DOWN,
    KEY_PAD_LEFT,
    KEY_PAD_RIGHT,
    KEY_PAD_LTRIGGER, /* the analogue triggers, read as buttons */
    KEY_PAD_RTRIGGER,
    KEY_COUNT
} Key;

/* the same world axes in both views: east and north, whichever way the camera looks */
typedef enum {
    ACT_MOVE_EAST,
    ACT_MOVE_WEST,
    ACT_MOVE_NORTH,
    ACT_MOVE_SOUTH,
    ACT_RUN,
    ACT_JUMP,
    ACT_ATTACK,
    ACT_SHEATHE,
    ACT_INTERACT,
    ACT_THROW,
    ACT_CROUCH,
    ACT_SIT,
    ACT_MENU,
    ACT_VIEW,
    ACT_ZOOM,
    ACT_FULLSCREEN,
    ACT_QUIT,
    ACT_DEBUG_HUD,
    ACT_DEBUG_PAUSE,
    ACT_DEBUG_STEP,
    ACT_DEBUG_HOUR_BACK,
    ACT_DEBUG_HOUR_FORWARD,
    ACT_DEBUG_TIME_SCALE,
    ACT_DEBUG_TELEPORT_1,
    ACT_DEBUG_TELEPORT_2,
    ACT_DEBUG_TELEPORT_3,
    ACT_DEBUG_TELEPORT_4,
    ACT_DEBUG_LAYER_1,
    ACT_DEBUG_LAYER_2,
    ACT_DEBUG_LAYER_3,
    ACT_DEBUG_LAYER_4,
    ACT_DEBUG_LAYER_5,
    ACT_DEBUG_LAYER_6,
    ACT_DEBUG_LAYER_7,
    ACT_DEBUG_LAYER_8,
    ACT_DEBUG_LAYER_9,
    ACT_COUNT /* also "no action": a key bound to nothing, an unknown name */
} Action;

typedef enum {
    PAD_AXIS_MOVE_EAST,  /* left stick, -1..1 */
    PAD_AXIS_MOVE_NORTH, /* left stick, -1..1, pushed away from the player = north */
    PAD_AXIS_LTRIGGER,   /* 0..1 */
    PAD_AXIS_RTRIGGER,
    PAD_AXIS_COUNT
} PadAxis;

/* plain data, part of Settings */
typedef struct {
    uint8_t action_of_key[KEY_COUNT]; /* an Action, or ACT_COUNT for a key bound to nothing */
    float stick_deadzone;             /* fraction of the stick's travel that reads as centred */
} InputConfig;

/* one simulation step's input */
typedef struct {
    Vec2 move;                /* east, north; length 0..1 (keys give 1, a stick is analogue) */
    Vec2 aim;                 /* unit: the last non-zero move direction; east before any */
    float throw_charge_s;     /* steps ACT_THROW has been held, as seconds; its final value
                                 stays for the step that reports the release */
    bool held[ACT_COUNT];     /* down during this step */
    bool pressed[ACT_COUNT];  /* went down: true for exactly one step per key-down */
    bool released[ACT_COUNT]; /* went up: true for exactly one step per key-up */
} Input;

/* the device side: which keys are down and which edges no step has reported yet */
typedef struct InputState InputState;

void input_config_defaults(InputConfig *config);
/* true for a settings.cfg key (or a whole "key=value" line) that is this module's to read */
bool input_config_owns(const char *key);
/* one settings.cfg pair: "key_<action>" = "<key>[,<key>...]" or "none", or "pad_deadzone".
 * The listed keys replace the action's keys and are taken from any action that had them.
 * False when it is not understood: a bad value puts that action (or the dead zone) back to
 * its default, an unknown key changes nothing. */
MUST_CHECK bool input_config_parse(InputConfig *config, const char *key, const char *value);
/* the value input_config_parse reads back, e.g. "w,up,pad_up"; cut short if `out` is small */
void input_config_format_keys(const InputConfig *config, Action action, char *out, size_t out_size);
const char *input_action_name(Action action);
Action input_action_from_name(const char *name); /* ACT_COUNT when unknown */

Input input_neutral(void); /* nothing held, no move, aim east */

/* copies `config`; NULL when there is no memory. input_destroy accepts NULL. */
MUST_CHECK InputState *input_create(const InputConfig *config);
void input_destroy(InputState *state);

/* fed by the platform, once per display frame: begin, then that frame's events */
void input_begin_frame(InputState *state);
void input_key_down(InputState *state, Key key); /* a repeat of a key already down is ignored */
void input_key_up(InputState *state, Key key);
void input_pad_axis(InputState *state, PadAxis axis, float value);
void input_pad_disconnect(InputState *state);     /* releases the pad's buttons and stick */
void input_tap(InputState *state, Action action); /* down and up at once: the window's X */

/* true in the display frame the action went down. For what must work while no step runs:
 * quit, fullscreen, the HUD, pause. Everything the simulation reads comes from a step. */
bool input_frame_pressed(const InputState *state, Action action);
/* the next step's Input. Reports at most one edge per action per step and keeps later ones
 * for the following steps, so no key-down or key-up is ever skipped or seen twice. */
void input_take_step(InputState *state, float dt_s, Input *out);
#endif
