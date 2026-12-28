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

#include "must_check.h"
#include "vec.h"

/* Every Key and its settings.cfg name, written once: KEY(SPACE, "space") gives KEY_SPACE here
 * and its row of the name table in input.c. A key is named for its position on a US keyboard, so
 * WASD stays put on any layout. */
/* clang-format off */
#define INPUT_KEYS(KEY) \
    KEY(A, "a") KEY(B, "b") KEY(C, "c") KEY(D, "d") KEY(E, "e") KEY(F, "f") KEY(G, "g") \
    KEY(H, "h") KEY(I, "i") KEY(J, "j") KEY(K, "k") KEY(L, "l") KEY(M, "m") KEY(N, "n") \
    KEY(O, "o") KEY(P, "p") KEY(Q, "q") KEY(R, "r") KEY(S, "s") KEY(T, "t") KEY(U, "u") \
    KEY(V, "v") KEY(W, "w") KEY(X, "x") KEY(Y, "y") KEY(Z, "z") \
    KEY(0, "0") KEY(1, "1") KEY(2, "2") KEY(3, "3") KEY(4, "4") KEY(5, "5") KEY(6, "6") \
    KEY(7, "7") KEY(8, "8") KEY(9, "9") \
    KEY(F1, "f1") KEY(F2, "f2") KEY(F3, "f3") KEY(F4, "f4") KEY(F5, "f5") KEY(F6, "f6") \
    KEY(F7, "f7") KEY(F8, "f8") KEY(F9, "f9") KEY(F10, "f10") KEY(F11, "f11") KEY(F12, "f12") \
    KEY(SPACE, "space") KEY(TAB, "tab") KEY(ESCAPE, "escape") KEY(ENTER, "enter") \
    KEY(KP_ENTER, "kp_enter") \
    KEY(BACKSPACE, "backspace") KEY(LSHIFT, "lshift") KEY(RSHIFT, "rshift") KEY(LCTRL, "lctrl") \
    KEY(RCTRL, "rctrl") KEY(LALT, "lalt") KEY(RALT, "ralt") KEY(UP, "up") KEY(DOWN, "down") \
    KEY(LEFT, "left") KEY(RIGHT, "right") KEY(COMMA, "comma") KEY(PERIOD, "period") \
    KEY(SLASH, "slash") KEY(SEMICOLON, "semicolon") KEY(QUOTE, "quote") \
    KEY(LBRACKET, "lbracket") KEY(RBRACKET, "rbracket") KEY(MINUS, "minus") \
    KEY(EQUALS, "equals") KEY(BACKSLASH, "backslash") KEY(GRAVE, "grave") \
    /* gamepad buttons from here on, Xbox naming; the analogue triggers read as buttons */ \
    KEY(PAD_A, "pad_a") KEY(PAD_B, "pad_b") KEY(PAD_X, "pad_x") KEY(PAD_Y, "pad_y") \
    KEY(PAD_BACK, "pad_back") KEY(PAD_START, "pad_start") KEY(PAD_LSTICK, "pad_lstick") \
    KEY(PAD_RSTICK, "pad_rstick") KEY(PAD_LSHOULDER, "pad_lshoulder") \
    KEY(PAD_RSHOULDER, "pad_rshoulder") KEY(PAD_UP, "pad_up") KEY(PAD_DOWN, "pad_down") \
    KEY(PAD_LEFT, "pad_left") KEY(PAD_RIGHT, "pad_right") KEY(PAD_LTRIGGER, "pad_ltrigger") \
    KEY(PAD_RTRIGGER, "pad_rtrigger")
/* clang-format on */

typedef enum {
    KEY_NONE,
#define KEY(id, name) KEY_##id,
    INPUT_KEYS(KEY)
#undef KEY
        KEY_COUNT
} Key;

/* The same world axes in both flat views: east and north. In the world view they are the screen's:
 * right and up (scene.c turns them). */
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
    ACT_BOW,
    ACT_FLASH,
    ACT_WHISTLE,
    ACT_CALL_RAIN,
    ACT_SEND_BOLT,
    ACT_ARCHERY,
    ACT_FIREWORK,
    ACT_PAUSE,
    ACT_VIEW,
    ACT_ZOOM,
    ACT_LOOK_UP,
    ACT_MAP,
    ACT_SHOWCASE,
    ACT_FULLSCREEN,
    ACT_QUIT,
    ACT_DEBUG_HUD,
    /* from here to the end: the keys that --debug turns on (input_config_drop_debug_keys) */
    ACT_DEBUG_PAUSE, /* these two act on the frame loop ... */
    ACT_DEBUG_SLOW,
    ACT_DEBUG_STEP, /* ... and from here on each one acts in a step, also while paused */
    ACT_DEBUG_HOUR_BACK,
    ACT_DEBUG_HOUR_FORWARD,
    ACT_DEBUG_DAY_BACK,
    ACT_DEBUG_DAY_FORWARD,
    ACT_DEBUG_TIME_SCALE,
    ACT_DEBUG_RAIN,
    ACT_DEBUG_FIRE,
    ACT_DEBUG_PLACE_1, /* the scene's places, SCENE_PLACES of them */
    ACT_DEBUG_PLACE_2,
    ACT_DEBUG_PLACE_3,
    ACT_DEBUG_PLACE_4,
    ACT_DEBUG_SCENE_1, /* the scene's own keys, SCENE_KEYS of them */
    ACT_DEBUG_SCENE_2,
    ACT_DEBUG_SCENE_3,
    ACT_DEBUG_SCENE_4,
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
    float wheel;              /* the mouse's, clicks forwards since the last step */
    bool held[ACT_COUNT];     /* down during this step */
    bool pressed[ACT_COUNT];  /* went down: true for one step per key-down */
    bool released[ACT_COUNT]; /* went up: true for one step per key-up */
} Input;

/* the device side: which keys are down and which edges no step has reported yet */
typedef struct InputState InputState;
/* a run of step Inputs kept in memory; input_script.h defines it and its text file */
typedef struct InputScript InputScript;

void input_config_defaults(InputConfig *config);
/* unbinds every debug key but the HUD's, so a player cannot press one by accident */
void input_config_drop_debug_keys(InputConfig *config);
/* the action whose keys the settings.cfg key "key_<action>" sets; ACT_COUNT for any other key */
Action input_config_action(const char *setting);
/* one settings.cfg pair: "key_<action>" = "<key>[,<key>...]" or "none". The listed keys
 * replace the action's keys and are taken from any action that had them. False when it is
 * not understood: a bad list puts that action back to its default keys, an unknown setting
 * changes nothing. */
MUST_CHECK bool input_config_parse(InputConfig *config, const char *key, const char *value);
const char *input_action_name(Action action);
Action input_action_from_name(const char *name); /* ACT_COUNT when unknown */

Input input_neutral(void); /* nothing held, no move, aim east */

/* copies `config`; NULL when there is no memory. input_destroy accepts NULL. */
MUST_CHECK InputState *input_create(const InputConfig *config);
void input_destroy(InputState *state);
void input_aim_ahead(InputState *state); /* up on the screen, until a move says otherwise */

/* fed by the platform, once per display frame: begin, then that frame's events */
void input_begin_frame(InputState *state);
void input_key_down(InputState *state, Key key); /* a repeat of a key already down is ignored */
void input_key_up(InputState *state, Key key);
void input_pad_axis(InputState *state, PadAxis axis, float value);
void input_wheel(InputState *state, float clicks); /* forwards */
void input_pad_disconnect(InputState *state);      /* releases the pad's buttons and stick */
void input_tap(InputState *state, Action action);  /* down and up at once: the window's X */

/* For the frame that ends a pause, before its steps: what was pressed while no step ran does
 * nothing any more. Whole taps (a down and its up) are dropped; a key that went down and is still
 * down counts as held but is never reported as pressed (the Space that chose Resume is no jump, a
 * walk key walks). A key held before the pause and let go in it is still `released`. */
void input_forget_presses(InputState *state);

/* For an action that went down in this frame: the next step reports it as `pressed`, not the
 * release of an earlier press that no step has taken yet. For frames with few steps or none. */
void input_press_next_step(InputState *state, Action action);

/* The keys that went down in this display frame, in their order; KEY_NONE past the last. For the
 * menu, whose keys are fixed: it works whatever the actions are bound to. */
Key input_frame_key(const InputState *state, int32_t nth);
/* true in the display frame the action went down. For what must work while no step runs:
 * quit, fullscreen, the HUD, pause. Everything the simulation reads comes from a step. */
bool input_frame_pressed(const InputState *state, Action action);
bool input_is_down(const InputState *state, Action action); /* one of its keys, now */
/* the next step's Input. Reports at most one edge per action per step and keeps later ones
 * for the following steps, so no key-down or key-up is skipped or seen twice. The one
 * exception is on purpose: more than two whole taps of an action between two steps (a
 * stalled frame) are merged into two. */
void input_take_step(InputState *state, float dt_s, Input *out);
/* From now on every Input that input_take_step hands out is also appended to `script`, or
 * is the next step of `script` instead of what the keys say (past its end: neutral). The
 * script is borrowed: keep it until the last input_take_step. Keys are still read while a script
 * plays, so input_frame_pressed keeps working and nothing piles up behind it. */
void input_record_to(InputState *state, InputScript *script);
void input_play_from(InputState *state, const InputScript *script);
#endif
