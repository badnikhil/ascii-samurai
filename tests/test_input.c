#include "check.h"

#include "platform.h"
#include "timestep.h"

#define DISPLAY_HZ 144
#define FRAME_144HZ_S (1.0 / DISPLAY_HZ)
#define EPS 1e-6

/* float dt may round one step out of the second */
TEST(one_second_of_144_hz_frames_runs_60_steps) {
    Timestep timestep = { 0 };
    int32_t steps = 0, frames_without_a_step = 0;
    for (int32_t frame = 0; frame < DISPLAY_HZ; frame++) {
        int32_t steps_now = timestep_advance(&timestep, FRAME_144HZ_S);
        steps += steps_now;
        frames_without_a_step += steps_now == 0;
    }
    CHECK(steps == SIM_HZ || steps == SIM_HZ - 1);
    CHECK_INT(frames_without_a_step, DISPLAY_HZ - steps); /* never two steps in one frame */
}

TEST(one_second_stall_runs_the_step_cap_and_carries_nothing) {
    Timestep timestep = { 0 };
    CHECK_INT(timestep_advance(&timestep, 1.0), MAX_STEPS_PER_FRAME);
    CHECK(timestep.accumulator_s < (double)SIM_DT_S);
}

TEST(alpha_is_the_part_of_a_step_left_over) {
    Timestep timestep = { 0 };
    CHECK_INT(timestep_advance(&timestep, 1.5 * (double)SIM_DT_S), 1);
    CHECK_NEAR(timestep_alpha(&timestep), 0.5, EPS);
}

/* the latch: a tap on a display frame that runs no step must still reach the next step */
TEST(key_edge_survives_a_frame_without_a_step) {
    Input input = { 0 };
    Timestep timestep = { 0 };
    input.pressed[ACT_PRIMARY] = true; /* platform_poll ORed the key-down in */
    CHECK_INT(timestep_advance(&timestep, FRAME_144HZ_S), 0);
    bool seen_by_a_step = false;
    for (int32_t frame = 0; frame < 3 && !seen_by_a_step; frame++) {
        int32_t steps = timestep_advance(&timestep, FRAME_144HZ_S);
        for (int32_t i = 0; i < steps; i++) {
            seen_by_a_step = input.pressed[ACT_PRIMARY];
            input_consume_sim(&input);
        }
    }
    CHECK(seen_by_a_step);
    CHECK(!input.pressed[ACT_PRIMARY]); /* consumed: the next step does not jump again */
}

TEST(sim_consume_leaves_the_app_actions) {
    Input input = { 0 };
    input.pressed[ACT_VIEW] = true;
    input.pressed[ACT_DEBUG] = true;
    input_consume_sim(&input);
    CHECK(!input.pressed[ACT_VIEW]);
    CHECK(input.pressed[ACT_DEBUG]);
}

TEST(app_consume_leaves_quit_for_the_loop) {
    Input input = { 0 };
    input.pressed[ACT_DEBUG] = true;
    input.pressed[ACT_QUIT] = true;
    input_consume_app(&input);
    CHECK(!input.pressed[ACT_DEBUG]);
    CHECK(input.pressed[ACT_QUIT]);
}
