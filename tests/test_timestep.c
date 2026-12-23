#include "selftest.h"

#include <math.h>

#include "check.h"
#include "timestep.h"

#define FRAME_144HZ_S (1.0 / 144.0)
#define EPS 1e-6f

static int32_t test_timestep_counts_whole_steps(void);
static int32_t test_timestep_clamps_a_long_frame(void);
static int32_t test_timestep_alpha_is_the_remainder(void);

int32_t test_timestep_run(void) {
    return test_timestep_counts_whole_steps() + test_timestep_clamps_a_long_frame() +
           test_timestep_alpha_is_the_remainder();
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
