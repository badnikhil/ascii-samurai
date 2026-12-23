#include "check.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "input.h"
#include "input_script.h"
#include "scene.h"
#include "settings.h"
#include "timestep.h"

#define EPS 1e-5f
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

typedef struct {
    InputState *state; /* with the default keys */
} DefaultKeys;

static bool default_keys_setup(DefaultKeys *fixture);
static void default_keys_teardown(DefaultKeys *fixture);
static Vec3 marker_walk(Scene *scene, InputState *state, Key key);
static InputState *default_state(void);
static InputState *state_with_deadzone(float deadzone);
static Input take_step(InputState *state);
static int32_t take_steps_counting_presses(InputState *state, Action action, int32_t steps);
static int32_t fill_taps(KeyEvent *events, double hold_s);
static LoopTally run_loop(double display_hz, double duration_s, KeyScript script);
static void check_taps_seen_once(double display_hz);

FIXTURE(DefaultKeys, default_keys_setup, default_keys_teardown)

TEST(every_action_has_its_own_name) {
    bool named = true;
    for (int32_t action = 0; action < ACT_COUNT; action++) {
        const char *name = input_action_name((Action)action);
        named = named && name && name[0] && input_action_from_name(name) == (Action)action;
    }
    CHECK(named);
    CHECK(input_action_from_name("nosuchaction") == ACT_COUNT);
}

TEST(default_keys) {
    InputConfig config;
    input_config_defaults(&config);
    const uint8_t *of = config.action_of_key;
    CHECK_INT(of[KEY_D], ACT_MOVE_EAST);
    CHECK_INT(of[KEY_A], ACT_MOVE_WEST);
    CHECK_INT(of[KEY_W], ACT_MOVE_NORTH);
    CHECK_INT(of[KEY_S], ACT_MOVE_SOUTH);
    CHECK_INT(of[KEY_RIGHT], ACT_MOVE_EAST);
    CHECK_INT(of[KEY_UP], ACT_MOVE_NORTH);
    CHECK_INT(of[KEY_SPACE], ACT_JUMP);
    CHECK_INT(of[KEY_J], ACT_ATTACK);
    CHECK_INT(of[KEY_K], ACT_SHEATHE);
    CHECK_INT(of[KEY_E], ACT_INTERACT);
    CHECK_INT(of[KEY_F], ACT_THROW);
    CHECK_INT(of[KEY_C], ACT_CROUCH);
    CHECK_INT(of[KEY_X], ACT_SIT);
    CHECK_INT(of[KEY_TAB], ACT_MENU);
    CHECK_INT(of[KEY_LSHIFT], ACT_RUN);
    CHECK_INT(of[KEY_RSHIFT], ACT_RUN);
    CHECK_INT(of[KEY_G], ACT_COUNT);
    CHECK_INT(of[KEY_NONE], ACT_COUNT);
}

TEST(every_key_name_reads_back) {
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
    CHECK(sizeof KEYS / sizeof KEYS[0] == KEY_COUNT - 1);
    CHECK(reads_back);
}

TEST(rebinding_replaces_and_takes_keys) {
    InputConfig config;
    input_config_defaults(&config);
    const uint8_t *of = config.action_of_key;
    CHECK(input_config_parse(&config, "key_jump", "j,pad_b"));
    CHECK_INT(of[KEY_J], ACT_JUMP);
    CHECK_INT(of[KEY_PAD_B], ACT_JUMP);
    CHECK_INT(of[KEY_SPACE], ACT_COUNT);
    CHECK_INT(of[KEY_PAD_A], ACT_COUNT);
    CHECK_INT(of[KEY_PAD_X], ACT_ATTACK); /* attack lost J and kept its other key */
    CHECK(input_config_parse(&config, "key_sit", "none"));
    CHECK_INT(of[KEY_X], ACT_COUNT);
    CHECK_INT(of[KEY_PAD_LSTICK], ACT_COUNT);
}

TEST(bad_binding_is_rejected) {
    InputConfig config, untouched;
    input_config_defaults(&config);
    untouched = config;
    CHECK(!input_config_parse(&config, "key_fly", "f"));
    CHECK(!input_config_parse(&config, "jump", "f"));
    CHECK(!input_config_parse(&config, "key_jump", "hyperspace"));
    CHECK(!input_config_parse(&config, "key_jump", ""));
    CHECK(!input_config_parse(&config, "key_jump", "j,"));
    CHECK(!input_config_parse(&config, "key_jump", ",j"));
    CHECK(!input_config_parse(&config, "key_jump", "J"));
    CHECK(!input_config_parse(&config, "key_jump", "j,hyperspace"));
    CHECK(!memcmp(&config, &untouched, sizeof config));
}

TEST(bad_key_list_puts_the_default_keys_back) {
    InputConfig config;
    input_config_defaults(&config);
    const uint8_t *of = config.action_of_key;
    CHECK(input_config_parse(&config, "key_jump", "j"));
    CHECK(!input_config_parse(&config, "key_jump", "u,hyperspace"));
    CHECK_INT(of[KEY_SPACE], ACT_JUMP);
    CHECK_INT(of[KEY_PAD_A], ACT_JUMP);
    CHECK_INT(of[KEY_J], ACT_COUNT);
    CHECK_INT(of[KEY_U], ACT_COUNT);
    CHECK_INT(of[KEY_W], ACT_MOVE_NORTH);
    CHECK(input_config_parse(&config, "key_attack", "space"));
    CHECK(!input_config_parse(&config, "key_fly", "space"));
    CHECK_INT(of[KEY_SPACE], ACT_ATTACK);
}

TEST(deadzone_setting_is_range_checked) {
    InputConfig config;
    input_config_defaults(&config);
    CHECK(input_config_parse(&config, "pad_deadzone", "0.35"));
    CHECK_NEAR(config.stick_deadzone, 0.35f, EPS);
    CHECK(!input_config_parse(&config, "pad_deadzone", "-0.1"));
    CHECK(!input_config_parse(&config, "pad_deadzone", "1"));
    CHECK(!input_config_parse(&config, "pad_deadzone", "nan"));
    CHECK(!input_config_parse(&config, "pad_deadzone", "0.2x"));
    CHECK(!input_config_parse(&config, "pad_deadzone", ""));
    CHECK_NEAR(config.stick_deadzone, 0.24f, EPS);
}

TEST_F(DefaultKeys, key_down_is_pressed_for_one_step) {
    InputState *state = fixture->state;
    input_key_down(state, KEY_SPACE);
    Input first = take_step(state), second = take_step(state);
    CHECK(first.pressed[ACT_JUMP]);
    CHECK(first.held[ACT_JUMP]);
    CHECK(!second.pressed[ACT_JUMP]);
    CHECK(second.held[ACT_JUMP]);
    CHECK(!first.pressed[ACT_ATTACK]);
    CHECK(!first.held[ACT_ATTACK]);
}

TEST_F(DefaultKeys, key_up_is_released_for_one_step) {
    InputState *state = fixture->state;
    input_key_down(state, KEY_SPACE);
    take_step(state);
    input_key_up(state, KEY_SPACE);
    Input first = take_step(state), second = take_step(state);
    CHECK(first.released[ACT_JUMP]);
    CHECK(!first.held[ACT_JUMP]);
    CHECK(!second.released[ACT_JUMP]);
    CHECK(!second.held[ACT_JUMP]);
}

TEST_F(DefaultKeys, tap_inside_a_step_is_held_for_one) {
    InputState *state = fixture->state;
    input_key_down(state, KEY_D);
    input_key_up(state, KEY_D);
    Input first = take_step(state), second = take_step(state), third = take_step(state);
    CHECK(first.pressed[ACT_MOVE_EAST]);
    CHECK(first.held[ACT_MOVE_EAST]);
    CHECK_NEAR(first.move.x, 1.0f, 0.0);
    CHECK(second.released[ACT_MOVE_EAST]);
    CHECK(!second.held[ACT_MOVE_EAST]);
    CHECK_NEAR(second.move.x, 0.0f, 0.0);
    CHECK(!third.pressed[ACT_MOVE_EAST]);
    CHECK(!third.released[ACT_MOVE_EAST]);
}

TEST_F(DefaultKeys, release_and_press_inside_a_step_are_both_seen) {
    InputState *state = fixture->state;
    input_key_down(state, KEY_SPACE);
    take_step(state);
    input_key_up(state, KEY_SPACE);
    input_key_down(state, KEY_SPACE);
    Input first = take_step(state), second = take_step(state);
    CHECK(first.released[ACT_JUMP]);
    CHECK(!first.pressed[ACT_JUMP]);
    CHECK(second.pressed[ACT_JUMP]);
    CHECK(second.held[ACT_JUMP]);
}

TEST_F(DefaultKeys, key_repeat_adds_no_edge) {
    InputState *state = fixture->state;
    input_key_down(state, KEY_SPACE);
    input_key_down(state, KEY_SPACE);
    CHECK_INT(take_steps_counting_presses(state, ACT_JUMP, 4), 1);
    input_key_up(state, KEY_SPACE);
    input_key_up(state, KEY_SPACE);
    Input after = take_step(state);
    CHECK(after.released[ACT_JUMP]);
    CHECK(!take_step(state).held[ACT_JUMP]);
}

TEST_F(DefaultKeys, second_key_of_an_action_adds_no_edge) {
    InputState *state = fixture->state;
    input_key_down(state, KEY_W);
    take_step(state);
    input_key_down(state, KEY_UP);
    CHECK(!take_step(state).pressed[ACT_MOVE_NORTH]);
    input_key_up(state, KEY_W);
    Input one_left = take_step(state);
    CHECK(one_left.held[ACT_MOVE_NORTH]);
    CHECK(!one_left.released[ACT_MOVE_NORTH]);
    input_key_up(state, KEY_UP);
    CHECK(take_step(state).released[ACT_MOVE_NORTH]);
}

TEST_F(DefaultKeys, unbound_key_does_nothing) {
    InputState *state = fixture->state;
    input_key_down(state, KEY_G);
    input_key_down(state, KEY_NONE);
    Input in = take_step(state);
    bool anything = false;
    for (int32_t action = 0; action < ACT_COUNT; action++) {
        anything = anything || in.held[action] || in.pressed[action] || in.released[action];
    }
    CHECK(!anything);
    input_key_up(state, KEY_G);
    input_key_up(state, KEY_NONE);
}

TEST_F(DefaultKeys, stall_keeps_two_taps_and_ends_released) {
    InputState *state = fixture->state;
    for (int32_t tap = 0; tap < STALL_TAPS; tap++) {
        input_key_down(state, KEY_SPACE);
        input_key_up(state, KEY_SPACE);
    }
    int32_t presses = take_steps_counting_presses(state, ACT_JUMP, 4 * STALL_TAPS);
    CHECK_INT(presses, PENDING_TAPS_KEPT);
    CHECK(!take_step(state).held[ACT_JUMP]);
    for (int32_t tap = 0; tap < STALL_TAPS; tap++) {
        input_key_down(state, KEY_SPACE);
        input_key_up(state, KEY_SPACE);
    }
    input_key_down(state, KEY_SPACE);
    take_steps_counting_presses(state, ACT_JUMP, 4 * STALL_TAPS);
    CHECK(take_step(state).held[ACT_JUMP]);
}

TEST_F(DefaultKeys, frame_pressed_lasts_one_frame) {
    InputState *state = fixture->state;
    input_begin_frame(state);
    input_key_down(state, KEY_ESCAPE);
    CHECK(input_frame_pressed(state, ACT_QUIT));
    CHECK(!input_frame_pressed(state, ACT_JUMP));
    input_begin_frame(state);
    CHECK(!input_frame_pressed(state, ACT_QUIT));
    CHECK(take_step(state).pressed[ACT_QUIT]);
}

/* hold throw, pause, tap jump three times and let go of throw, resume */
TEST_F(DefaultKeys, taps_during_a_pause_are_forgotten_but_a_release_is_kept) {
    InputState *state = fixture->state;
    input_key_down(state, KEY_F);
    for (int32_t step = 0; step < CHARGE_STEPS; step++) {
        take_step(state);
    }
    for (int32_t tap = 0; tap < PAUSED_TAPS; tap++) { /* one paused frame per tap, no step */
        input_begin_frame(state);
        input_key_down(state, KEY_SPACE);
        CHECK(input_frame_pressed(state, ACT_JUMP));
        input_key_up(state, KEY_SPACE);
        input_forget_taps(state);
    }
    input_begin_frame(state);
    input_key_up(state, KEY_F);
    input_forget_taps(state);
    Input resumed = take_step(state);
    CHECK(resumed.released[ACT_THROW]);
    CHECK_NEAR(resumed.throw_charge_s, CHARGE_STEPS * SIM_DT_S, EPS);
    CHECK(!resumed.pressed[ACT_JUMP]);
    CHECK_INT(take_steps_counting_presses(state, ACT_JUMP, 8), 0);
}

TEST_F(DefaultKeys, a_press_held_through_a_pause_is_kept) {
    InputState *state = fixture->state;
    input_begin_frame(state);
    input_key_down(state, KEY_SPACE);
    input_key_up(state, KEY_SPACE);
    input_key_down(state, KEY_SPACE); /* a tap, then down and still down when the pause ends */
    input_forget_taps(state);
    Input resumed = take_step(state);
    CHECK(resumed.pressed[ACT_JUMP]);
    CHECK(resumed.held[ACT_JUMP]);
    CHECK_INT(take_steps_counting_presses(state, ACT_JUMP, 8), 0);
}

TEST_F(DefaultKeys, tap_is_one_press) {
    InputState *state = fixture->state;
    input_begin_frame(state);
    input_tap(state, ACT_QUIT);
    CHECK(input_frame_pressed(state, ACT_QUIT));
    CHECK_INT(take_steps_counting_presses(state, ACT_QUIT, 4), 1);
    CHECK(!take_step(state).held[ACT_QUIT]);
    input_begin_frame(state);
    input_key_down(state, KEY_ESCAPE);
    input_begin_frame(state);
    input_tap(state, ACT_QUIT);
    CHECK(input_frame_pressed(state, ACT_QUIT));
}

TEST_F(DefaultKeys, recording_keeps_every_input_handed_out) {
    InputState *state = fixture->state;
    InputScript tape;
    REQUIRE(input_script_init(&tape, TAPE_STEPS));
    take_step(state);
    input_record_to(state, &tape);
    input_key_down(state, KEY_D);
    Input first = take_step(state), second = take_step(state);
    CHECK_INT(tape.count, 2);
    CHECK(tape.steps[0].pressed[ACT_MOVE_EAST]);
    CHECK(tape.steps[0].move.x == first.move.x);
    CHECK(!tape.steps[1].pressed[ACT_MOVE_EAST]);
    CHECK(tape.steps[1].held[ACT_MOVE_EAST]);
    CHECK(second.held[ACT_MOVE_EAST]);
    input_script_shutdown(&tape);
}

TEST_F(DefaultKeys, playing_replaces_the_keys_from_its_first_step) {
    InputState *state = fixture->state;
    InputScript tape;
    REQUIRE(input_script_init(&tape, TAPE_STEPS));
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
    CHECK(first.pressed[ACT_JUMP]);
    CHECK(!first.pressed[ACT_QUIT]);
    CHECK_NEAR(second.move.y, 1.0f, 0.0);
    CHECK(!second.pressed[ACT_JUMP]);
    CHECK(!beyond.held[ACT_QUIT]);
    CHECK_NEAR(beyond.move.y, 0.0f, 0.0);
    CHECK(input_frame_pressed(state, ACT_QUIT));
    input_script_shutdown(&tape);
}

TEST_F(DefaultKeys, diagonal_move_is_normalised) {
    InputState *state = fixture->state;
    input_key_down(state, KEY_D);
    Vec2 east = take_step(state).move;
    input_key_down(state, KEY_W);
    Vec2 north_east = take_step(state).move;
    CHECK_NEAR(east.x, 1.0f, 0.0);
    CHECK_NEAR(east.y, 0.0f, 0.0);
    CHECK_NEAR(hypotf(north_east.x, north_east.y), 1.0f, EPS);
    CHECK_NEAR(north_east.x, north_east.y, EPS);
    CHECK(north_east.x > 0.0f);
}

TEST_F(DefaultKeys, opposite_keys_cancel) {
    InputState *state = fixture->state;
    input_key_down(state, KEY_A);
    input_key_down(state, KEY_D);
    input_key_down(state, KEY_S);
    Vec2 move = take_step(state).move;
    CHECK_NEAR(move.x, 0.0f, 0.0);
    CHECK_NEAR(move.y, -1.0f, 0.0);
}

TEST(stick_deadzone_and_full_travel) {
    InputState *state = state_with_deadzone(0.2f);
    REQUIRE(state != NULL);
    input_pad_axis(state, PAD_AXIS_MOVE_EAST, 0.15f);
    Vec2 resting = take_step(state).move;
    input_pad_axis(state, PAD_AXIS_MOVE_EAST, 0.6f);
    Vec2 half = take_step(state).move;
    input_pad_axis(state, PAD_AXIS_MOVE_EAST, 1.0f);
    input_pad_axis(state, PAD_AXIS_MOVE_NORTH, 1.0f);
    Vec2 corner = take_step(state).move;
    CHECK_NEAR(resting.x, 0.0f, 0.0);
    CHECK_NEAR(resting.y, 0.0f, 0.0);
    CHECK_NEAR(half.x, 0.5f, EPS); /* (0.6 - 0.2) / (1 - 0.2) */
    CHECK_NEAR(hypotf(corner.x, corner.y), 1.0f, EPS);
    input_destroy(state);
}

/* 0 / 0 if the dead-zone test let a length of exactly 0 through */
TEST(centred_stick_is_no_move_at_dead_zone_zero) {
    InputState *state = state_with_deadzone(0.0f);
    REQUIRE(state != NULL);
    Input in = take_step(state);
    CHECK_NEAR(in.move.x, 0.0f, 0.0);
    CHECK_NEAR(in.move.y, 0.0f, 0.0);
    CHECK_NEAR(in.aim.x, 1.0f, 0.0);
    CHECK_NEAR(in.aim.y, 0.0f, 0.0);
    input_destroy(state);
}

TEST_F(DefaultKeys, stick_and_keys_stay_inside_unit_length) {
    InputState *state = fixture->state;
    input_pad_axis(state, PAD_AXIS_MOVE_EAST, 1.0f);
    input_key_down(state, KEY_D);
    Vec2 move = take_step(state).move;
    CHECK_NEAR(move.x, 1.0f, EPS);
    CHECK_NEAR(move.y, 0.0f, 0.0);
}

TEST_F(DefaultKeys, aim_keeps_the_last_move_direction) {
    InputState *state = fixture->state;
    Vec2 at_start = take_step(state).aim;
    input_key_down(state, KEY_W);
    Vec2 moving = take_step(state).aim;
    input_key_up(state, KEY_W);
    take_step(state);
    Vec2 stopped = take_step(state).aim;
    input_pad_axis(state, PAD_AXIS_MOVE_EAST, -0.6f);
    Vec2 slow_west = take_step(state).aim;
    CHECK_NEAR(at_start.x, 1.0f, 0.0);
    CHECK_NEAR(at_start.y, 0.0f, 0.0);
    CHECK_NEAR(moving.x, 0.0f, 0.0);
    CHECK_NEAR(moving.y, 1.0f, 0.0);
    CHECK_NEAR(stopped.x, 0.0f, 0.0);
    CHECK_NEAR(stopped.y, 1.0f, 0.0);
    CHECK_NEAR(slow_west.x, -1.0f, EPS);
    CHECK_NEAR(slow_west.y, 0.0f, 0.0);
}

TEST_F(DefaultKeys, throw_charge_counts_held_steps) {
    InputState *state = fixture->state;
    const int32_t held_steps = 30;
    CHECK_NEAR(take_step(state).throw_charge_s, 0.0f, 0.0);
    input_key_down(state, KEY_F);
    Input in = take_step(state);
    CHECK_NEAR(in.throw_charge_s, SIM_DT_S, EPS);
    for (int32_t i = 1; i < held_steps; i++) {
        in = take_step(state);
    }
    CHECK_NEAR(in.throw_charge_s, 0.5f, EPS);
    input_key_up(state, KEY_F);
    in = take_step(state);
    CHECK(in.released[ACT_THROW]);
    CHECK_NEAR(in.throw_charge_s, 0.5f, EPS);
    CHECK_NEAR(take_step(state).throw_charge_s, 0.0f, 0.0);
}

TEST_F(DefaultKeys, trigger_has_hysteresis) {
    InputState *state = fixture->state;
    input_pad_axis(state, PAD_AXIS_RTRIGGER, 0.5f);
    CHECK(!take_step(state).held[ACT_RUN]);
    input_pad_axis(state, PAD_AXIS_RTRIGGER, 0.7f);
    CHECK(take_step(state).pressed[ACT_RUN]);
    input_pad_axis(state, PAD_AXIS_RTRIGGER, 0.5f);
    CHECK(take_step(state).held[ACT_RUN]);
    input_pad_axis(state, PAD_AXIS_RTRIGGER, 0.3f);
    CHECK(take_step(state).released[ACT_RUN]);
}

TEST_F(DefaultKeys, pad_disconnect_releases_only_the_pad) {
    InputState *state = fixture->state;
    input_key_down(state, KEY_PAD_A);
    input_key_down(state, KEY_W);
    input_pad_axis(state, PAD_AXIS_MOVE_EAST, 1.0f);
    input_pad_axis(state, PAD_AXIS_RTRIGGER, 1.0f);
    take_step(state);
    input_pad_disconnect(state);
    Input in = take_step(state);
    CHECK(in.released[ACT_JUMP]);
    CHECK(in.released[ACT_RUN]);
    CHECK_NEAR(in.move.x, 0.0f, 0.0);
    CHECK(in.held[ACT_MOVE_NORTH]);
    CHECK_NEAR(in.move.y, 1.0f, 0.0);
}

TEST(no_press_lost_at_144_hz) {
    check_taps_seen_once(144.0);
}

TEST(no_press_doubled_at_30_hz) {
    check_taps_seen_once(30.0);
}

TEST(every_press_seen_once_at_60_hz) {
    check_taps_seen_once(60.0);
}

TEST(flick_is_pressed_once_and_held) {
    KeyEvent events[2 * TAP_COUNT];
    KeyScript flicks = { events, fill_taps(events, TAP_FLICK_S) };
    double duration_s = TAP_FIRST_S + TAP_COUNT * TAP_EVERY_S + HOLD_S;
    LoopTally fast = run_loop(144.0, duration_s, flicks), slow = run_loop(30.0, duration_s, flicks);
    CHECK_INT(fast.pressed_steps, TAP_COUNT);
    CHECK_INT(slow.pressed_steps, TAP_COUNT);
    CHECK_INT(fast.held_steps, TAP_COUNT);
    CHECK(slow.held_steps >= TAP_COUNT);
    CHECK(slow.held_steps <= 2 * TAP_COUNT);
}

TEST(held_key_repeats_nothing) {
    KeyEvent events[KEY_REPEAT_EVENTS + 2];
    int32_t count = 0;
    events[count++] = (KeyEvent){ HOLD_FROM_S, TAPPED_KEY, true };
    for (int32_t repeat = 1; repeat <= KEY_REPEAT_EVENTS; repeat++) {
        events[count++] = (KeyEvent){ HOLD_FROM_S + repeat * KEY_REPEAT_EVERY_S, TAPPED_KEY, true };
    }
    events[count++] = (KeyEvent){ HOLD_FROM_S + HOLD_S, TAPPED_KEY, false };
    LoopTally tally = run_loop(144.0, HOLD_FROM_S + 2 * HOLD_S, (KeyScript){ events, count });
    CHECK_INT(tally.pressed_steps, 1);
    CHECK_INT(tally.released_steps, 1);
    CHECK_INT(tally.pressed_frames, 1);
    CHECK(abs(tally.held_steps - (int32_t)(HOLD_S * SIM_HZ)) <= 1);
}

TEST(settings_line_rebinds_a_key) {
    Settings settings;
    settings_defaults(&settings);
    CHECK_INT(settings.input.action_of_key[KEY_SPACE], ACT_JUMP);
    CHECK(settings_parse_line(&settings, "key_jump=j,space\n"));
    CHECK_INT(settings.input.action_of_key[KEY_J], ACT_JUMP);
    CHECK_INT(settings.input.action_of_key[KEY_SPACE], ACT_JUMP);
    CHECK(settings_parse_line(&settings, "pad_deadzone=0.3\n"));
    CHECK_NEAR(settings.input.stick_deadzone, 0.3f, EPS);
    CHECK(!settings_parse_line(&settings, "key_jump=hyperspace\n"));
}

/* prints three warnings naming the scratch file on stderr */
TEST(bad_key_lines_in_the_file_still_start_the_game) {
    const char *path = test_tmp_path("keys.cfg");
    FILE *file = fopen(path, "w");
    REQUIRE(file != NULL);
    fputs("view=side\nkey_jump=hyperspace\nkey_fly=f\npad_deadzone=7\nkey_attack=u\n", file);
    fclose(file);
    Settings settings;
    settings_defaults(&settings);
    CHECK(settings_load(&settings, path));
    CHECK_INT(settings.input.action_of_key[KEY_SPACE], ACT_JUMP);
    CHECK_NEAR(settings.input.stick_deadzone, 0.24f, EPS);
    CHECK(settings.view == VIEW_SIDE);
    CHECK_INT(settings.input.action_of_key[KEY_U], ACT_ATTACK);
}

TEST(move_keys_mean_the_same_in_both_views) {
    for (int32_t view = 0; view < VIEW_KIND_COUNT; view++) {
        InputState *state = default_state();
        REQUIRE(state != NULL);
        Scene scene;
        REQUIRE(scene_init(&scene, &(SceneConfig){ NULL, { .seed = 1 }, (ViewKind)view, 8.0f }));
        Vec3 north = marker_walk(&scene, state, KEY_W), east = marker_walk(&scene, state, KEY_D);
        Vec3 south = marker_walk(&scene, state, KEY_S), west = marker_walk(&scene, state, KEY_A);
        CHECK(north.y > WALKED_AT_LEAST_M);
        CHECK_NEAR(north.x, 0.0f, 0.0);
        CHECK(east.x > WALKED_AT_LEAST_M);
        CHECK_NEAR(east.y, 0.0f, 0.0);
        CHECK(south.y < -WALKED_AT_LEAST_M);
        CHECK_NEAR(south.x, 0.0f, 0.0);
        CHECK(west.x < -WALKED_AT_LEAST_M);
        CHECK_NEAR(west.y, 0.0f, 0.0);
        scene_shutdown(&scene);
        input_destroy(state);
    }
}

static bool default_keys_setup(DefaultKeys *fixture) {
    fixture->state = default_state();
    return fixture->state != NULL;
}

static void default_keys_teardown(DefaultKeys *fixture) {
    input_destroy(fixture->state);
}

/* holds `key` for a second of steps; returns how far the marker moved */
static Vec3 marker_walk(Scene *scene, InputState *state, Key key) {
    const Vec3 from = scene->sim.world.ents[scene->marker].pos;
    input_key_down(state, key);
    scene_run_steps(scene, state, WALK_STEPS);
    input_key_up(state, key);
    take_step(state);
    const Vec3 to = scene->sim.world.ents[scene->marker].pos;
    return (Vec3){ to.x - from.x, to.y - from.y, to.z - from.z };
}

static InputState *default_state(void) {
    InputConfig config;
    input_config_defaults(&config);
    return input_create(&config);
}

static InputState *state_with_deadzone(float deadzone) {
    InputConfig config;
    input_config_defaults(&config);
    config.stick_deadzone = deadzone;
    return input_create(&config);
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
    if (!CHECK(state != NULL) || !CHECK(input_script_init(&tape, LOOP_TAPE_STEPS))) {
        input_destroy(state);
        return tally;
    }
    input_record_to(state, &tape);
    static Scene scene;
    CHECK(scene_init(&scene, &(SceneConfig){ NULL, { .seed = 1 }, VIEW_TOPDOWN, 8.0f }));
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
    tally.world_steps = (int32_t)sim_step_count(&scene.sim);
    tally.zoom = scene.zoom;
    scene_shutdown(&scene);
    input_script_shutdown(&tape);
    input_destroy(state);
    return tally;
}

static void check_taps_seen_once(double display_hz) {
    KeyEvent events[2 * TAP_COUNT];
    KeyScript taps = { events, fill_taps(events, TAP_HOLD_S) };
    LoopTally tally = run_loop(display_hz, TAP_FIRST_S + TAP_COUNT * TAP_EVERY_S + HOLD_S, taps);
    CHECK(display_hz <= SIM_HZ || tally.frames_without_step > 0);
    CHECK(display_hz >= SIM_HZ || tally.most_steps_in_a_frame >= 2);
    CHECK_INT(tally.pressed_steps, TAP_COUNT);
    CHECK_INT(tally.released_steps, TAP_COUNT);
    CHECK_INT(tally.pressed_frames, TAP_COUNT);
    CHECK(tally.inputs_taken == tally.steps_asked);
    CHECK(tally.world_steps == tally.steps_asked);
    CHECK_INT(tally.zoom, TAP_COUNT % ZOOM_STEPS);
}
