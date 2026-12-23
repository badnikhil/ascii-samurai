#include "selftest.h"

#include <math.h>

#include "check.h"
#include "platform.h"
#include "timestep.h"

#define FRAME_144HZ_S (1.0 / 144.0)
#define EPS 1e-6f

static int32_t test_timestep_counts_whole_steps(void);
static int32_t test_timestep_clamps_a_long_frame(void);
static int32_t test_timestep_alpha_is_the_remainder(void);
static int32_t test_edge_survives_a_frame_without_a_step(void);
static int32_t test_consume_clears_only_its_group(void);

int32_t test_input_run(void) {
    return test_timestep_counts_whole_steps() + test_timestep_clamps_a_long_frame() +
           test_timestep_alpha_is_the_remainder() + test_edge_survives_a_frame_without_a_step() +
           test_consume_clears_only_its_group();
}

/* 144 display frames hold 60 sim steps, never two in one frame */
static int32_t test_timestep_counts_whole_steps(void) {
    int32_t failures = 0;
    Timestep t = { 0 };
    int32_t steps = 0, zero_step_frames = 0;
    for (int32_t f = 0; f < 144; f++) {
        int32_t n = timestep_advance(&t, FRAME_144HZ_S);
        steps += n;
        zero_step_frames += n == 0;
    }
    CHECK(steps == 60 || steps == 59,
          "one second of 144 Hz frames runs 60 steps (float dt may round one)");
    CHECK(zero_step_frames == 144 - steps, "every other frame runs no step");
    return failures;
}

static int32_t test_timestep_clamps_a_long_frame(void) {
    int32_t failures = 0;
    Timestep t = { 0 };
    CHECK(timestep_advance(&t, 1.0) == MAX_STEPS_PER_FRAME,
          "a one-second stall runs the cap, not 60");
    CHECK(t.accumulator_s < (double)SIM_DT_S, "nothing is carried past the cap");
    return failures;
}

static int32_t test_timestep_alpha_is_the_remainder(void) {
    int32_t failures = 0;
    Timestep t = { 0 };
    CHECK(timestep_advance(&t, 1.5 * (double)SIM_DT_S) == 1, "one and a half steps: one runs");
    CHECK(fabsf(timestep_alpha(&t) - 0.5f) < EPS, "the half step left over is alpha 0.5");
    return failures;
}

/* the latch: a tap on a frame that runs no step must still reach the next step */
static int32_t test_edge_survives_a_frame_without_a_step(void) {
    int32_t failures = 0;
    Input in = { 0 };
    Timestep t = { 0 };
    in.pressed[ACT_PRIMARY] = true;                  /* platform_poll ORed the key-down in */
    int32_t n = timestep_advance(&t, FRAME_144HZ_S); /* 6.9 ms < 16.7 ms: no step this frame */
    CHECK(n == 0, "the first 144 Hz frame runs no step");
    bool seen = false;
    for (int32_t f = 0; f < 3 && !seen; f++) {
        n = timestep_advance(&t, FRAME_144HZ_S);
        for (int32_t i = 0; i < n; i++) {
            seen = in.pressed[ACT_PRIMARY];
            input_consume_sim(&in);
        }
    }
    CHECK(seen, "the step that finally runs sees the latched edge");
    CHECK(!in.pressed[ACT_PRIMARY], "and consumes it, so the next step does not jump again");
    return failures;
}

static int32_t test_consume_clears_only_its_group(void) {
    int32_t failures = 0;
    Input in = { 0 };
    in.pressed[ACT_VIEW] = true;
    in.pressed[ACT_DEBUG] = true;
    in.pressed[ACT_QUIT] = true;
    input_consume_sim(&in);
    CHECK(!in.pressed[ACT_VIEW] && in.pressed[ACT_DEBUG], "sim consume leaves app actions");
    input_consume_app(&in);
    CHECK(!in.pressed[ACT_DEBUG] && in.pressed[ACT_QUIT], "app consume leaves quit for the loop");
    return failures;
}
