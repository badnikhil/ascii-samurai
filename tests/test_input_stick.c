#include <math.h>
#include <stdio.h>

#include "check.h"

#include "input.h"
#include "input_fixture.h"

static InputState *state_with_deadzone(float deadzone);

FIXTURE(DefaultKeys, default_keys_setup, default_keys_teardown)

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

static InputState *state_with_deadzone(float deadzone) {
    InputConfig config;
    input_config_defaults(&config);
    config.stick_deadzone = deadzone;
    return input_create(&config);
}
