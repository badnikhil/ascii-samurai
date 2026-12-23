#include "selftest.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "check.h"
#include "input.h"
#include "input_script.h"
#include "scene.h"
#include "timestep.h"

#define EPS 1e-5f
#define KEYS_FILE_PATH "build/test-input-keys.cfg"
#define TAP_COUNT 100
#define TAPPED_KEY KEY_Z /* zoom: the scene counts its presses, three to a cycle */
#define TAPPED_ACTION ACT_ZOOM
#define LOOP_TAPE_STEPS 2048
#define TAPE_STEPS 8
#define TAP_FIRST_S 0.05
#define TAP_EVERY_S 0.137 /* lands the taps on every phase of a 144, 60 or 30 Hz frame */
#define TAP_HOLD_S 0.04
#define TAP_FLICK_S 0.002 /* down and up inside one display frame */
#define HOLD_FROM_S 0.1003
#define HOLD_S 1.0
#define KEY_REPEAT_EVERY_S 0.03
#define KEY_REPEAT_EVENTS 32
#define STALL_TAPS 3
#define PAUSED_TAPS 3
#define CHARGE_STEPS 30
#define PENDING_TAPS_KEPT 2 /* MAX_PENDING_EDGES / 2 in input.c */
#define WALK_STEPS SIM_HZ
#define WALKED_AT_LEAST_M 1.0f

typedef struct {
    double time_s;
    Key key;
    bool is_down;
} KeyEvent;

typedef struct {
    const KeyEvent *events;
    int32_t count;
} KeyScript;

typedef struct {
    int32_t pressed_steps, released_steps, held_steps;
    int32_t pressed_frames, frames_without_step, most_steps_in_a_frame;
    int32_t steps_asked, inputs_taken, world_steps; /* all three equal when the loop is right */
    int32_t zoom;                                   /* the scene's, after every press */
} LoopTally;

static int32_t test_every_action_has_its_own_name(void);
static int32_t test_default_keys(void);
static int32_t test_every_key_name_reads_back(void);
static int32_t test_rebinding_replaces_and_takes_keys(void);
static int32_t test_bad_binding_is_rejected(void);
static int32_t test_bad_key_list_puts_the_default_keys_back(void);
static int32_t test_deadzone_setting_is_range_checked(void);
static int32_t test_key_down_is_pressed_for_one_step(void);
static int32_t test_key_up_is_released_for_one_step(void);
static int32_t test_tap_inside_a_step_is_held_for_one(void);
static int32_t test_release_and_press_inside_a_step_are_both_seen(void);
static int32_t test_key_repeat_adds_no_edge(void);
static int32_t test_second_key_of_an_action_adds_no_edge(void);
static int32_t test_unbound_key_does_nothing(void);
static int32_t test_stall_keeps_two_taps_and_ends_released(void);
static int32_t test_frame_pressed_lasts_one_frame(void);
static int32_t test_taps_during_a_pause_are_forgotten_but_a_release_is_kept(void);
static int32_t test_a_press_held_through_a_pause_is_kept(void);
static int32_t test_tap_is_one_press(void);
static int32_t test_recording_keeps_every_input_handed_out(void);
static int32_t test_playing_replaces_the_keys_from_its_first_step(void);
static int32_t test_diagonal_move_is_normalised(void);
static int32_t test_opposite_keys_cancel(void);
static int32_t test_stick_deadzone_and_full_travel(void);
static int32_t test_centred_stick_is_no_move_at_dead_zone_zero(void);
static int32_t test_stick_and_keys_stay_inside_unit_length(void);
static int32_t test_aim_keeps_the_last_move_direction(void);
static int32_t test_throw_charge_counts_held_steps(void);
static int32_t test_trigger_has_hysteresis(void);
static int32_t test_pad_disconnect_releases_only_the_pad(void);
static int32_t test_no_press_lost_at_144_hz(void);
static int32_t test_no_press_doubled_at_30_hz(void);
static int32_t test_every_press_seen_once_at_60_hz(void);
static int32_t test_flick_is_pressed_once_and_held(void);
static int32_t test_held_key_repeats_nothing(void);
static int32_t test_settings_line_rebinds_a_key(void);
static int32_t test_bad_key_lines_in_the_file_still_start_the_game(void);
static int32_t test_move_keys_mean_the_same_in_both_views(void);
static Vec3 marker_walk(Scene *scene, InputState *state, Key key);
static InputState *default_state(void);
static InputState *state_of(const InputConfig *config);
static Input take_step(InputState *state);
static int32_t take_steps_counting_presses(InputState *state, Action action, int32_t steps);
static int32_t fill_taps(KeyEvent *events, double hold_s);
static LoopTally run_loop(double display_hz, double duration_s, KeyScript script);
static int32_t check_taps_seen_once(double display_hz);

int32_t test_input_run(void) {
    return test_every_action_has_its_own_name() + test_default_keys() +
           test_every_key_name_reads_back() + test_rebinding_replaces_and_takes_keys() +
           test_bad_binding_is_rejected() + test_bad_key_list_puts_the_default_keys_back() +
           test_deadzone_setting_is_range_checked() + test_key_down_is_pressed_for_one_step() +
           test_key_up_is_released_for_one_step() + test_tap_inside_a_step_is_held_for_one() +
           test_release_and_press_inside_a_step_are_both_seen() + test_key_repeat_adds_no_edge() +
           test_second_key_of_an_action_adds_no_edge() + test_unbound_key_does_nothing() +
           test_stall_keeps_two_taps_and_ends_released() + test_frame_pressed_lasts_one_frame() +
           test_taps_during_a_pause_are_forgotten_but_a_release_is_kept() +
           test_a_press_held_through_a_pause_is_kept() + test_tap_is_one_press() +
           test_recording_keeps_every_input_handed_out() +
           test_playing_replaces_the_keys_from_its_first_step() +
           test_diagonal_move_is_normalised() + test_opposite_keys_cancel() +
           test_stick_deadzone_and_full_travel() +
           test_centred_stick_is_no_move_at_dead_zone_zero() +
           test_stick_and_keys_stay_inside_unit_length() +
           test_aim_keeps_the_last_move_direction() + test_throw_charge_counts_held_steps() +
           test_trigger_has_hysteresis() + test_pad_disconnect_releases_only_the_pad() +
           test_no_press_lost_at_144_hz() + test_no_press_doubled_at_30_hz() +
           test_every_press_seen_once_at_60_hz() + test_flick_is_pressed_once_and_held() +
           test_held_key_repeats_nothing() + test_settings_line_rebinds_a_key() +
           test_bad_key_lines_in_the_file_still_start_the_game() +
           test_move_keys_mean_the_same_in_both_views();
}

static int32_t test_every_action_has_its_own_name(void) {
    int32_t failures = 0;
    bool named = true;
    for (int32_t action = 0; action < ACT_COUNT; action++) {
        const char *name = input_action_name((Action)action);
        named = named && name && name[0] && input_action_from_name(name) == (Action)action;
    }
    CHECK(named, "every action has a name that reads back as that action");
    CHECK(input_action_from_name("nosuchaction") == ACT_COUNT, "an unknown name is no action");
    return failures;
}

static int32_t test_default_keys(void) {
    int32_t failures = 0;
    InputConfig config;
    input_config_defaults(&config);
    const uint8_t *of = config.action_of_key;
    CHECK(of[KEY_D] == ACT_MOVE_EAST && of[KEY_A] == ACT_MOVE_WEST && of[KEY_W] == ACT_MOVE_NORTH &&
              of[KEY_S] == ACT_MOVE_SOUTH,
          "WASD is east / west / north / south");
    CHECK(of[KEY_RIGHT] == ACT_MOVE_EAST && of[KEY_UP] == ACT_MOVE_NORTH, "arrows walk too");
    CHECK(of[KEY_SPACE] == ACT_JUMP && of[KEY_J] == ACT_ATTACK && of[KEY_K] == ACT_SHEATHE &&
              of[KEY_E] == ACT_INTERACT && of[KEY_F] == ACT_THROW && of[KEY_C] == ACT_CROUCH &&
              of[KEY_X] == ACT_SIT && of[KEY_TAB] == ACT_MENU,
          "the hero keys");
    CHECK(of[KEY_LSHIFT] == ACT_RUN && of[KEY_RSHIFT] == ACT_RUN, "either shift runs");
    CHECK(of[KEY_G] == ACT_COUNT && of[KEY_NONE] == ACT_COUNT, "other keys are bound to nothing");
    return failures;
}

static int32_t test_every_key_name_reads_back(void) {
    int32_t failures = 0;
    static const struct {
        Key key;
        const char *name;
    } KEYS[] = {
#define KEY(id, name) { KEY_##id, name },
        INPUT_KEYS(KEY)
#undef KEY
    };
    bool reads_back = true;
    for (size_t i = 0; i < sizeof KEYS / sizeof KEYS[0]; i++) {
        InputConfig parsed, only_this_key;
        memset(&only_this_key, 0, sizeof only_this_key);
        memset(only_this_key.action_of_key, ACT_COUNT, sizeof only_this_key.action_of_key);
        parsed = only_this_key;
        only_this_key.action_of_key[KEYS[i].key] = ACT_JUMP;
        reads_back =
            reads_back && input_config_parse(&parsed, "key_jump", KEYS[i].name) &&
            !memcmp(parsed.action_of_key, only_this_key.action_of_key, sizeof parsed.action_of_key);
    }
    CHECK(sizeof KEYS / sizeof KEYS[0] == KEY_COUNT - 1, "the list names every key but KEY_NONE");
    CHECK(reads_back, "every key's name binds that key and no other");
    return failures;
}

static int32_t test_rebinding_replaces_and_takes_keys(void) {
    int32_t failures = 0;
    InputConfig config;
    input_config_defaults(&config);
    const uint8_t *of = config.action_of_key;
    CHECK(input_config_parse(&config, "key_jump", "j,pad_b"), "a key list is accepted");
    CHECK(of[KEY_J] == ACT_JUMP && of[KEY_PAD_B] == ACT_JUMP, "the listed keys now jump");
    CHECK(of[KEY_SPACE] == ACT_COUNT && of[KEY_PAD_A] == ACT_COUNT, "the old jump keys are free");
    CHECK(of[KEY_PAD_X] == ACT_ATTACK, "attack lost J and kept its other key");
    CHECK(input_config_parse(&config, "key_sit", "none"), "none is accepted");
    CHECK(of[KEY_X] == ACT_COUNT && of[KEY_PAD_LSTICK] == ACT_COUNT, "and leaves sit without keys");
    return failures;
}

static int32_t test_bad_binding_is_rejected(void) {
    int32_t failures = 0;
    InputConfig config, untouched;
    input_config_defaults(&config);
    untouched = config;
    CHECK(!input_config_parse(&config, "key_fly", "f"), "unknown action");
    CHECK(!input_config_parse(&config, "jump", "f"), "a key without the key_ prefix");
    CHECK(!input_config_parse(&config, "key_jump", "hyperspace"), "unknown key");
    CHECK(!input_config_parse(&config, "key_jump", ""), "empty list");
    CHECK(!input_config_parse(&config, "key_jump", "j,"), "trailing comma");
    CHECK(!input_config_parse(&config, "key_jump", ",j"), "leading comma");
    CHECK(!input_config_parse(&config, "key_jump", "J"), "names are lower case");
    CHECK(!input_config_parse(&config, "key_jump", "j,hyperspace"), "one bad key in a list");
    CHECK(!memcmp(&config, &untouched, sizeof config), "rejected lines leave the defaults");
    return failures;
}

static int32_t test_bad_key_list_puts_the_default_keys_back(void) {
    int32_t failures = 0;
    InputConfig config;
    input_config_defaults(&config);
    const uint8_t *of = config.action_of_key;
    CHECK(input_config_parse(&config, "key_jump", "j"), "a good line rebinds jump to J");
    CHECK(!input_config_parse(&config, "key_jump", "u,hyperspace"), "a bad line is rejected");
    CHECK(of[KEY_SPACE] == ACT_JUMP && of[KEY_PAD_A] == ACT_JUMP,
          "jump has its default keys again");
    CHECK(of[KEY_J] == ACT_COUNT && of[KEY_U] == ACT_COUNT, "and neither J nor the bad line's U");
    CHECK(of[KEY_W] == ACT_MOVE_NORTH, "other actions are as they were");
    CHECK(input_config_parse(&config, "key_attack", "space"), "attack takes Space");
    CHECK(!input_config_parse(&config, "key_fly", "space"), "an unknown action is rejected");
    CHECK(of[KEY_SPACE] == ACT_ATTACK, "and takes no key from anyone");
    return failures;
}

static int32_t test_deadzone_setting_is_range_checked(void) {
    int32_t failures = 0;
    InputConfig config;
    input_config_defaults(&config);
    CHECK(input_config_parse(&config, "pad_deadzone", "0.35") &&
              fabsf(config.stick_deadzone - 0.35f) < EPS,
          "a dead zone inside the range is stored");
    CHECK(!input_config_parse(&config, "pad_deadzone", "-0.1"), "negative");
    CHECK(!input_config_parse(&config, "pad_deadzone", "1"), "the whole travel");
    CHECK(!input_config_parse(&config, "pad_deadzone", "nan"), "not a number");
    CHECK(!input_config_parse(&config, "pad_deadzone", "0.2x"), "trailing junk");
    CHECK(!input_config_parse(&config, "pad_deadzone", ""), "empty");
    CHECK(fabsf(config.stick_deadzone - 0.24f) < EPS, "a rejected value puts the default back");
    return failures;
}

static int32_t test_key_down_is_pressed_for_one_step(void) {
    int32_t failures = 0;
    InputState *state = default_state();
    input_key_down(state, KEY_SPACE);
    Input first = take_step(state), second = take_step(state);
    CHECK(first.pressed[ACT_JUMP] && first.held[ACT_JUMP], "the first step sees the press");
    CHECK(!second.pressed[ACT_JUMP] && second.held[ACT_JUMP], "the next step only sees it held");
    CHECK(!first.pressed[ACT_ATTACK] && !first.held[ACT_ATTACK], "other actions are untouched");
    input_destroy(state);
    return failures;
}

static int32_t test_key_up_is_released_for_one_step(void) {
    int32_t failures = 0;
    InputState *state = default_state();
    input_key_down(state, KEY_SPACE);
    take_step(state);
    input_key_up(state, KEY_SPACE);
    Input first = take_step(state), second = take_step(state);
    CHECK(first.released[ACT_JUMP] && !first.held[ACT_JUMP], "the first step sees the release");
    CHECK(!second.released[ACT_JUMP] && !second.held[ACT_JUMP], "the next step sees nothing");
    input_destroy(state);
    return failures;
}

static int32_t test_tap_inside_a_step_is_held_for_one(void) {
    int32_t failures = 0;
    InputState *state = default_state();
    input_key_down(state, KEY_D);
    input_key_up(state, KEY_D);
    Input first = take_step(state), second = take_step(state), third = take_step(state);
    CHECK(first.pressed[ACT_MOVE_EAST] && first.held[ACT_MOVE_EAST] && first.move.x == 1.0f,
          "the tap is one step of walking");
    CHECK(second.released[ACT_MOVE_EAST] && !second.held[ACT_MOVE_EAST] && second.move.x == 0.0f,
          "the release comes one step later");
    CHECK(!third.pressed[ACT_MOVE_EAST] && !third.released[ACT_MOVE_EAST], "then nothing");
    input_destroy(state);
    return failures;
}

static int32_t test_release_and_press_inside_a_step_are_both_seen(void) {
    int32_t failures = 0;
    InputState *state = default_state();
    input_key_down(state, KEY_SPACE);
    take_step(state);
    input_key_up(state, KEY_SPACE);
    input_key_down(state, KEY_SPACE);
    Input first = take_step(state), second = take_step(state);
    CHECK(first.released[ACT_JUMP] && !first.pressed[ACT_JUMP], "the release is reported first");
    CHECK(second.pressed[ACT_JUMP] && second.held[ACT_JUMP], "the new press one step later");
    input_destroy(state);
    return failures;
}

static int32_t test_key_repeat_adds_no_edge(void) {
    int32_t failures = 0;
    InputState *state = default_state();
    input_key_down(state, KEY_SPACE);
    input_key_down(state, KEY_SPACE);
    CHECK(take_steps_counting_presses(state, ACT_JUMP, 4) == 1, "a repeated key-down is one press");
    input_key_up(state, KEY_SPACE);
    input_key_up(state, KEY_SPACE);
    Input after = take_step(state);
    CHECK(after.released[ACT_JUMP] && !take_step(state).held[ACT_JUMP],
          "one key-up releases it; a second changes nothing");
    input_destroy(state);
    return failures;
}

static int32_t test_second_key_of_an_action_adds_no_edge(void) {
    int32_t failures = 0;
    InputState *state = default_state();
    input_key_down(state, KEY_W);
    take_step(state);
    input_key_down(state, KEY_UP);
    CHECK(!take_step(state).pressed[ACT_MOVE_NORTH], "the second key is not a second press");
    input_key_up(state, KEY_W);
    Input one_left = take_step(state);
    CHECK(one_left.held[ACT_MOVE_NORTH] && !one_left.released[ACT_MOVE_NORTH],
          "still held by the other key");
    input_key_up(state, KEY_UP);
    CHECK(take_step(state).released[ACT_MOVE_NORTH], "released when the last key goes up");
    input_destroy(state);
    return failures;
}

static int32_t test_unbound_key_does_nothing(void) {
    int32_t failures = 0;
    InputState *state = default_state();
    input_key_down(state, KEY_G);
    input_key_down(state, KEY_NONE);
    Input in = take_step(state);
    bool anything = false;
    for (int32_t action = 0; action < ACT_COUNT; action++) {
        anything = anything || in.held[action] || in.pressed[action] || in.released[action];
    }
    CHECK(!anything, "a key bound to nothing and an unknown key change no action");
    input_key_up(state, KEY_G);
    input_key_up(state, KEY_NONE);
    input_destroy(state);
    return failures;
}

static int32_t test_stall_keeps_two_taps_and_ends_released(void) {
    int32_t failures = 0;
    InputState *state = default_state();
    for (int32_t tap = 0; tap < STALL_TAPS; tap++) {
        input_key_down(state, KEY_SPACE);
        input_key_up(state, KEY_SPACE);
    }
    int32_t presses = take_steps_counting_presses(state, ACT_JUMP, 4 * STALL_TAPS);
    CHECK(presses == PENDING_TAPS_KEPT, "taps beyond the queue merge instead of replaying late");
    CHECK(!take_step(state).held[ACT_JUMP], "and the action ends released, as the key is");
    for (int32_t tap = 0; tap < STALL_TAPS; tap++) {
        input_key_down(state, KEY_SPACE);
        input_key_up(state, KEY_SPACE);
    }
    input_key_down(state, KEY_SPACE);
    take_steps_counting_presses(state, ACT_JUMP, 4 * STALL_TAPS);
    CHECK(take_step(state).held[ACT_JUMP], "after an overflow that ends down, it ends held");
    input_destroy(state);
    return failures;
}

static int32_t test_frame_pressed_lasts_one_frame(void) {
    int32_t failures = 0;
    InputState *state = default_state();
    input_begin_frame(state);
    input_key_down(state, KEY_ESCAPE);
    CHECK(input_frame_pressed(state, ACT_QUIT), "true in the frame of the key-down");
    CHECK(!input_frame_pressed(state, ACT_JUMP), "other actions stay false");
    input_begin_frame(state);
    CHECK(!input_frame_pressed(state, ACT_QUIT), "false in the next frame while still held");
    CHECK(take_step(state).pressed[ACT_QUIT], "a new frame does not eat the step's press");
    input_destroy(state);
    return failures;
}

/* hold throw, pause, tap jump three times and let go of throw, resume */
static int32_t test_taps_during_a_pause_are_forgotten_but_a_release_is_kept(void) {
    int32_t failures = 0;
    InputState *state = default_state();
    input_key_down(state, KEY_F);
    for (int32_t step = 0; step < CHARGE_STEPS; step++) {
        take_step(state);
    }
    for (int32_t tap = 0; tap < PAUSED_TAPS; tap++) { /* one paused frame per tap, no step */
        input_begin_frame(state);
        input_key_down(state, KEY_SPACE);
        CHECK(input_frame_pressed(state, ACT_JUMP), "a paused frame still sees the key go down");
        input_key_up(state, KEY_SPACE);
        input_forget_taps(state);
    }
    input_begin_frame(state);
    input_key_up(state, KEY_F);
    input_forget_taps(state);
    Input resumed = take_step(state);
    CHECK(resumed.released[ACT_THROW],
          "the throw key let go during the pause is released after it");
    CHECK(fabsf(resumed.throw_charge_s - CHARGE_STEPS * SIM_DT_S) < EPS,
          "with the charge it had when the pause began");
    CHECK(!resumed.pressed[ACT_JUMP] && take_steps_counting_presses(state, ACT_JUMP, 8) == 0,
          "and none of the taps made during the pause jumps");
    input_destroy(state);
    return failures;
}

static int32_t test_a_press_held_through_a_pause_is_kept(void) {
    int32_t failures = 0;
    InputState *state = default_state();
    input_begin_frame(state);
    input_key_down(state, KEY_SPACE);
    input_key_up(state, KEY_SPACE);
    input_key_down(state, KEY_SPACE); /* a tap, then down and still down when the pause ends */
    input_forget_taps(state);
    Input resumed = take_step(state);
    CHECK(resumed.pressed[ACT_JUMP] && resumed.held[ACT_JUMP], "the key that is down is one press");
    CHECK(take_steps_counting_presses(state, ACT_JUMP, 8) == 0, "and the tap before it is gone");
    input_destroy(state);
    return failures;
}

static int32_t test_tap_is_one_press(void) {
    int32_t failures = 0;
    InputState *state = default_state();
    input_begin_frame(state);
    input_tap(state, ACT_QUIT);
    CHECK(input_frame_pressed(state, ACT_QUIT), "the frame sees it");
    CHECK(take_steps_counting_presses(state, ACT_QUIT, 4) == 1, "the steps see one press");
    CHECK(!take_step(state).held[ACT_QUIT], "and nothing stays held");
    input_begin_frame(state);
    input_key_down(state, KEY_ESCAPE);
    input_begin_frame(state);
    input_tap(state, ACT_QUIT);
    CHECK(input_frame_pressed(state, ACT_QUIT), "a tap shows even while a key holds the action");
    input_destroy(state);
    return failures;
}

static int32_t test_recording_keeps_every_input_handed_out(void) {
    int32_t failures = 0;
    InputState *state = default_state();
    InputScript tape;
    if (!input_script_init(&tape, TAPE_STEPS)) {
        CHECK(false, "input_script_init");
        return failures;
    }
    take_step(state);
    input_record_to(state, &tape);
    input_key_down(state, KEY_D);
    Input first = take_step(state), second = take_step(state);
    CHECK(tape.count == 2, "one entry per step taken since recording began");
    CHECK(tape.steps[0].pressed[ACT_MOVE_EAST] && tape.steps[0].move.x == first.move.x,
          "the first entry is the first Input handed out");
    CHECK(!tape.steps[1].pressed[ACT_MOVE_EAST] && tape.steps[1].held[ACT_MOVE_EAST] &&
              second.held[ACT_MOVE_EAST],
          "the second is the second");
    input_script_shutdown(&tape);
    input_destroy(state);
    return failures;
}

static int32_t test_playing_replaces_the_keys_from_its_first_step(void) {
    int32_t failures = 0;
    InputState *state = default_state();
    InputScript tape;
    if (!input_script_init(&tape, TAPE_STEPS)) {
        CHECK(false, "input_script_init");
        return failures;
    }
    Input jump = input_neutral(), walk = input_neutral();
    jump.pressed[ACT_JUMP] = true;
    walk.move.y = 1.0f;
    input_script_append(&tape, &jump);
    input_script_append(&tape, &walk);
    take_step(state); /* steps taken before playing starts do not count */
    input_play_from(state, &tape);
    input_begin_frame(state);
    input_key_down(state, KEY_ESCAPE);
    Input first = take_step(state), second = take_step(state), beyond = take_step(state);
    CHECK(first.pressed[ACT_JUMP] && !first.pressed[ACT_QUIT],
          "step 0 of the script, not the keys");
    CHECK(second.move.y == 1.0f && !second.pressed[ACT_JUMP], "then step 1");
    CHECK(!beyond.held[ACT_QUIT] && beyond.move.y == 0.0f, "past the end nothing is held");
    CHECK(input_frame_pressed(state, ACT_QUIT), "the keyboard still reaches the frame edge");
    input_script_shutdown(&tape);
    input_destroy(state);
    return failures;
}

static int32_t test_diagonal_move_is_normalised(void) {
    int32_t failures = 0;
    InputState *state = default_state();
    input_key_down(state, KEY_D);
    Vec2 east = take_step(state).move;
    input_key_down(state, KEY_W);
    Vec2 north_east = take_step(state).move;
    CHECK(east.x == 1.0f && east.y == 0.0f, "one key is a unit move along its axis");
    CHECK(fabsf(hypotf(north_east.x, north_east.y) - 1.0f) < EPS, "a diagonal has length 1");
    CHECK(fabsf(north_east.x - north_east.y) < EPS && north_east.x > 0.0f, "and points north-east");
    input_destroy(state);
    return failures;
}

static int32_t test_opposite_keys_cancel(void) {
    int32_t failures = 0;
    InputState *state = default_state();
    input_key_down(state, KEY_A);
    input_key_down(state, KEY_D);
    input_key_down(state, KEY_S);
    Vec2 move = take_step(state).move;
    CHECK(move.x == 0.0f && move.y == -1.0f, "east and west cancel; south is left");
    input_destroy(state);
    return failures;
}

static int32_t test_stick_deadzone_and_full_travel(void) {
    int32_t failures = 0;
    InputConfig config;
    input_config_defaults(&config);
    config.stick_deadzone = 0.2f;
    InputState *state = state_of(&config);
    input_pad_axis(state, PAD_AXIS_MOVE_EAST, 0.15f);
    Vec2 resting = take_step(state).move;
    input_pad_axis(state, PAD_AXIS_MOVE_EAST, 0.6f);
    Vec2 half = take_step(state).move;
    input_pad_axis(state, PAD_AXIS_MOVE_EAST, 1.0f);
    input_pad_axis(state, PAD_AXIS_MOVE_NORTH, 1.0f);
    Vec2 corner = take_step(state).move;
    CHECK(resting.x == 0.0f && resting.y == 0.0f, "inside the dead zone is no move");
    CHECK(fabsf(half.x - 0.5f) < EPS, "(0.6 - 0.2) / (1 - 0.2) = half speed");
    CHECK(fabsf(hypotf(corner.x, corner.y) - 1.0f) < EPS,
          "the corner of a square gate is length 1");
    input_destroy(state);
    return failures;
}

/* 0 / 0 if the dead-zone test let a length of exactly 0 through */
static int32_t test_centred_stick_is_no_move_at_dead_zone_zero(void) {
    int32_t failures = 0;
    InputConfig config;
    input_config_defaults(&config);
    config.stick_deadzone = 0.0f;
    InputState *state = state_of(&config);
    Input in = take_step(state);
    CHECK(in.move.x == 0.0f && in.move.y == 0.0f,
          "no gamepad, dead zone 0: the move is 0, not NaN");
    CHECK(in.aim.x == 1.0f && in.aim.y == 0.0f, "and the aim is still east");
    input_destroy(state);
    return failures;
}

static int32_t test_stick_and_keys_stay_inside_unit_length(void) {
    int32_t failures = 0;
    InputState *state = default_state();
    input_pad_axis(state, PAD_AXIS_MOVE_EAST, 1.0f);
    input_key_down(state, KEY_D);
    Vec2 move = take_step(state).move;
    CHECK(fabsf(move.x - 1.0f) < EPS && move.y == 0.0f, "stick plus key is still length 1");
    input_destroy(state);
    return failures;
}

static int32_t test_aim_keeps_the_last_move_direction(void) {
    int32_t failures = 0;
    InputState *state = default_state();
    Vec2 at_start = take_step(state).aim;
    input_key_down(state, KEY_W);
    Vec2 moving = take_step(state).aim;
    input_key_up(state, KEY_W);
    take_step(state);
    Vec2 stopped = take_step(state).aim;
    input_pad_axis(state, PAD_AXIS_MOVE_EAST, -0.6f);
    Vec2 slow_west = take_step(state).aim;
    CHECK(at_start.x == 1.0f && at_start.y == 0.0f, "east before any move");
    CHECK(moving.x == 0.0f && moving.y == 1.0f, "north while walking north");
    CHECK(stopped.x == 0.0f && stopped.y == 1.0f, "still north after stopping");
    CHECK(fabsf(slow_west.x + 1.0f) < EPS && slow_west.y == 0.0f, "unit length at half stick");
    input_destroy(state);
    return failures;
}

static int32_t test_throw_charge_counts_held_steps(void) {
    int32_t failures = 0;
    InputState *state = default_state();
    const int32_t held_steps = 30;
    CHECK(take_step(state).throw_charge_s == 0.0f, "no charge before the key");
    input_key_down(state, KEY_F);
    Input in = take_step(state);
    CHECK(fabsf(in.throw_charge_s - SIM_DT_S) < EPS, "one step held is one step of charge");
    for (int32_t i = 1; i < held_steps; i++) {
        in = take_step(state);
    }
    CHECK(fabsf(in.throw_charge_s - 0.5f) < EPS, "30 steps held is 0.5 s");
    input_key_up(state, KEY_F);
    in = take_step(state);
    CHECK(in.released[ACT_THROW] && fabsf(in.throw_charge_s - 0.5f) < EPS,
          "the release step still carries the charge");
    CHECK(take_step(state).throw_charge_s == 0.0f, "and the step after has none");
    input_destroy(state);
    return failures;
}

static int32_t test_trigger_has_hysteresis(void) {
    int32_t failures = 0;
    InputState *state = default_state();
    input_pad_axis(state, PAD_AXIS_RTRIGGER, 0.5f);
    CHECK(!take_step(state).held[ACT_RUN], "half pull from rest is not a press");
    input_pad_axis(state, PAD_AXIS_RTRIGGER, 0.7f);
    CHECK(take_step(state).pressed[ACT_RUN], "past the press point it is");
    input_pad_axis(state, PAD_AXIS_RTRIGGER, 0.5f);
    CHECK(take_step(state).held[ACT_RUN], "easing back to half pull keeps it held");
    input_pad_axis(state, PAD_AXIS_RTRIGGER, 0.3f);
    CHECK(take_step(state).released[ACT_RUN], "below the release point it lets go");
    input_destroy(state);
    return failures;
}

static int32_t test_pad_disconnect_releases_only_the_pad(void) {
    int32_t failures = 0;
    InputState *state = default_state();
    input_key_down(state, KEY_PAD_A);
    input_key_down(state, KEY_W);
    input_pad_axis(state, PAD_AXIS_MOVE_EAST, 1.0f);
    input_pad_axis(state, PAD_AXIS_RTRIGGER, 1.0f);
    take_step(state);
    input_pad_disconnect(state);
    Input in = take_step(state);
    CHECK(in.released[ACT_JUMP] && in.released[ACT_RUN], "pad buttons and triggers let go");
    CHECK(in.move.x == 0.0f, "the stick is centred");
    CHECK(in.held[ACT_MOVE_NORTH] && in.move.y == 1.0f, "the keyboard key is still down");
    input_destroy(state);
    return failures;
}

static int32_t test_no_press_lost_at_144_hz(void) {
    return check_taps_seen_once(144.0);
}

static int32_t test_no_press_doubled_at_30_hz(void) {
    return check_taps_seen_once(30.0);
}

static int32_t test_every_press_seen_once_at_60_hz(void) {
    return check_taps_seen_once(60.0);
}

static int32_t test_flick_is_pressed_once_and_held(void) {
    int32_t failures = 0;
    KeyEvent events[2 * TAP_COUNT];
    KeyScript flicks = { events, fill_taps(events, TAP_FLICK_S) };
    double duration_s = TAP_FIRST_S + TAP_COUNT * TAP_EVERY_S + HOLD_S;
    LoopTally fast = run_loop(144.0, duration_s, flicks), slow = run_loop(30.0, duration_s, flicks);
    CHECK(fast.pressed_steps == TAP_COUNT && slow.pressed_steps == TAP_COUNT,
          "a 2 ms tap is one press at 144 Hz and at 30 Hz");
    CHECK(fast.held_steps == TAP_COUNT, "at 144 Hz each is held for exactly one step");
    CHECK(slow.held_steps >= TAP_COUNT && slow.held_steps <= 2 * TAP_COUNT,
          "at 30 Hz for one step, or two when the tap straddles a frame");
    return failures;
}

static int32_t test_held_key_repeats_nothing(void) {
    int32_t failures = 0;
    KeyEvent events[KEY_REPEAT_EVENTS + 2];
    int32_t count = 0;
    events[count++] = (KeyEvent){ HOLD_FROM_S, TAPPED_KEY, true };
    for (int32_t repeat = 1; repeat <= KEY_REPEAT_EVENTS; repeat++) {
        events[count++] = (KeyEvent){ HOLD_FROM_S + repeat * KEY_REPEAT_EVERY_S, TAPPED_KEY, true };
    }
    events[count++] = (KeyEvent){ HOLD_FROM_S + HOLD_S, TAPPED_KEY, false };
    LoopTally tally = run_loop(144.0, HOLD_FROM_S + 2 * HOLD_S, (KeyScript){ events, count });
    CHECK(tally.pressed_steps == 1 && tally.released_steps == 1 && tally.pressed_frames == 1,
          "a key held for a second, auto-repeating, is one press and one release");
    CHECK(abs(tally.held_steps - (int32_t)(HOLD_S * SIM_HZ)) <= 1, "and is held for 60 steps");
    return failures;
}

static int32_t test_settings_line_rebinds_a_key(void) {
    int32_t failures = 0;
    Settings settings;
    settings_defaults(&settings);
    CHECK(settings.input.action_of_key[KEY_SPACE] == ACT_JUMP, "settings start with the defaults");
    CHECK(settings_parse_line(&settings, "key_jump=j,space\n") &&
              settings.input.action_of_key[KEY_J] == ACT_JUMP &&
              settings.input.action_of_key[KEY_SPACE] == ACT_JUMP,
          "a key_ line in settings.cfg rebinds");
    CHECK(settings_parse_line(&settings, "pad_deadzone=0.3\n") &&
              fabsf(settings.input.stick_deadzone - 0.3f) < EPS,
          "pad_deadzone is a setting");
    CHECK(!settings_parse_line(&settings, "key_jump=hyperspace\n"), "a bad key fails the line");
    return failures;
}

/* prints three warnings naming build/test-input-keys.cfg on stderr */
static int32_t test_bad_key_lines_in_the_file_still_start_the_game(void) {
    int32_t failures = 0;
    FILE *file = fopen(KEYS_FILE_PATH, "w");
    if (!file) {
        CHECK(false, "cannot write the settings file");
        return failures;
    }
    fputs("view=side\nkey_jump=hyperspace\nkey_fly=f\npad_deadzone=7\nkey_attack=u\n", file);
    fclose(file);
    Settings settings;
    settings_defaults(&settings);
    CHECK(settings_load(&settings, KEYS_FILE_PATH), "the file loads: the game would start");
    CHECK(settings.input.action_of_key[KEY_SPACE] == ACT_JUMP, "jump keeps its default key");
    CHECK(fabsf(settings.input.stick_deadzone - 0.24f) < EPS, "the dead zone keeps its default");
    CHECK(settings.view == VIEW_SIDE && settings.input.action_of_key[KEY_U] == ACT_ATTACK,
          "the good lines around the bad ones are applied");
    return failures;
}

static int32_t test_move_keys_mean_the_same_in_both_views(void) {
    int32_t failures = 0;
    for (int32_t view = 0; view < VIEW_KIND_COUNT; view++) {
        InputState *state = default_state();
        Scene scene;
        scene_init(&scene, 1, (ViewKind)view, 8.0f);
        Vec3 north = marker_walk(&scene, state, KEY_W), east = marker_walk(&scene, state, KEY_D);
        Vec3 south = marker_walk(&scene, state, KEY_S), west = marker_walk(&scene, state, KEY_A);
        CHECK(north.y > WALKED_AT_LEAST_M && north.x == 0.0f, "W walks north (+y) only");
        CHECK(east.x > WALKED_AT_LEAST_M && east.y == 0.0f, "D walks east (+x) only");
        CHECK(south.y < -WALKED_AT_LEAST_M && south.x == 0.0f, "S walks south only");
        CHECK(west.x < -WALKED_AT_LEAST_M && west.y == 0.0f, "A walks west only");
        input_destroy(state);
    }
    return failures;
}

/* holds `key` for a second of steps; returns how far the marker moved */
static Vec3 marker_walk(Scene *scene, InputState *state, Key key) {
    const Vec3 from = scene->world.ents[scene->marker].pos;
    input_key_down(state, key);
    for (int32_t step = 0; step < WALK_STEPS; step++) {
        Input in = take_step(state);
        scene_apply_input(scene, &in);
        scene_step(scene);
    }
    input_key_up(state, key);
    take_step(state);
    const Vec3 to = scene->world.ents[scene->marker].pos;
    return (Vec3){ to.x - from.x, to.y - from.y, to.z - from.z };
}

static InputState *default_state(void) {
    InputConfig config;
    input_config_defaults(&config);
    return state_of(&config);
}

/* no test can go on without its state, so running out of memory ends the run */
static InputState *state_of(const InputConfig *config) {
    InputState *state = input_create(config);
    if (!state) {
        printf("FAIL: input_create (%s:%d)\n", __FILE__, __LINE__);
        exit(1);
    }
    return state;
}

static Input take_step(InputState *state) {
    Input in;
    input_take_step(state, SIM_DT_S, &in);
    return in;
}

static int32_t take_steps_counting_presses(InputState *state, Action action, int32_t steps) {
    int32_t presses = 0;
    for (int32_t i = 0; i < steps; i++) {
        presses += take_step(state).pressed[action];
    }
    return presses;
}

/* TAP_COUNT taps of the tapped key; returns the number of events */
static int32_t fill_taps(KeyEvent *events, double hold_s) {
    for (int32_t tap = 0; tap < TAP_COUNT; tap++) {
        double down_s = TAP_FIRST_S + tap * TAP_EVERY_S;
        events[2 * tap] = (KeyEvent){ down_s, TAPPED_KEY, true };
        events[2 * tap + 1] = (KeyEvent){ down_s + hold_s, TAPPED_KEY, false };
    }
    return 2 * TAP_COUNT;
}

/* The game loop (main.c run_window) on a display of `display_hz`, with the loop's own parts:
 * each frame takes the events that are due, asks timestep_advance for the steps and hands
 * them to scene_run_steps. Tallies what the frames, the steps and the scene saw of the
 * tapped action. */
static LoopTally run_loop(double display_hz, double duration_s, KeyScript script) {
    LoopTally tally = { 0 };
    InputState *state = default_state();
    InputScript tape;
    if (!input_script_init(&tape, LOOP_TAPE_STEPS)) {
        printf("FAIL: input_script_init (%s:%d)\n", __FILE__, __LINE__);
        exit(1);
    }
    input_record_to(state, &tape);
    static Scene scene;
    scene_init(&scene, 1, VIEW_TOPDOWN, 8.0f);
    const double frame_s = 1.0 / display_hz;
    Timestep clock = { 0 };
    int32_t next_event = 0;
    for (int32_t frame = 1; frame * frame_s <= duration_s; frame++) {
        input_begin_frame(state);
        for (; next_event < script.count && script.events[next_event].time_s <= frame * frame_s;
             next_event++) {
            const KeyEvent *event = &script.events[next_event];
            if (event->is_down) {
                input_key_down(state, event->key);
            } else {
                input_key_up(state, event->key);
            }
        }
        tally.pressed_frames += input_frame_pressed(state, TAPPED_ACTION);
        int32_t steps = timestep_advance(&clock, frame_s);
        scene_run_steps(&scene, state, steps);
        tally.steps_asked += steps;
        tally.frames_without_step += steps == 0;
        tally.most_steps_in_a_frame =
            steps > tally.most_steps_in_a_frame ? steps : tally.most_steps_in_a_frame;
    }
    for (uint32_t step = 0; step < tape.count; step++) {
        tally.pressed_steps += tape.steps[step].pressed[TAPPED_ACTION];
        tally.released_steps += tape.steps[step].released[TAPPED_ACTION];
        tally.held_steps += tape.steps[step].held[TAPPED_ACTION];
    }
    tally.inputs_taken = (int32_t)tape.count;
    tally.world_steps = (int32_t)scene.world.step;
    tally.zoom = scene.zoom;
    input_script_shutdown(&tape);
    input_destroy(state);
    return tally;
}

static int32_t check_taps_seen_once(double display_hz) {
    int32_t failures = 0;
    KeyEvent events[2 * TAP_COUNT];
    KeyScript taps = { events, fill_taps(events, TAP_HOLD_S) };
    LoopTally tally = run_loop(display_hz, TAP_FIRST_S + TAP_COUNT * TAP_EVERY_S + HOLD_S, taps);
    CHECK(display_hz <= SIM_HZ || tally.frames_without_step > 0,
          "a display faster than the sim has frames with no step (the lost-press case)");
    CHECK(display_hz >= SIM_HZ || tally.most_steps_in_a_frame >= 2,
          "a display slower than the sim has frames with two steps (the doubled-press case)");
    CHECK(tally.pressed_steps == TAP_COUNT, "every key-down is pressed in exactly one step");
    CHECK(tally.released_steps == TAP_COUNT, "every key-up is released in exactly one step");
    CHECK(tally.pressed_frames == TAP_COUNT, "every key-down is pressed in exactly one frame");
    CHECK(tally.inputs_taken == tally.steps_asked && tally.world_steps == tally.steps_asked,
          "the loop takes one Input for each step and the world steps once on it");
    CHECK(tally.zoom == TAP_COUNT % ZOOM_STEPS, "the scene acted on every press exactly once");
    return failures;
}
