#include "debug_pace.h"

static bool step_key_pressed(const InputState *input);
static void press_step_keys(InputState *input);

int32_t debug_pace_steps(DebugPace *pace, InputState *input, Timestep *timestep, double elapsed_s) {
    bool was_paused = pace->paused;
    pace->paused ^= input_frame_pressed(input, ACT_DEBUG_PAUSE);
    pace->slow ^= input_frame_pressed(input, ACT_DEBUG_SLOW);
    bool step_key = step_key_pressed(input);
    if (pace->paused && !step_key) {
        return 0;
    }
    if (was_paused) {
        input_forget_presses(input);
    }
    if (!pace->paused && !pace->slow) {
        return timestep_advance(timestep, elapsed_s);
    }
    press_step_keys(input);
    int32_t steps = pace->paused ? 0 : timestep_advance(timestep, elapsed_s * DEBUG_SLOW_MOTION);
    return step_key && steps == 0 ? 1 : steps;
}

const char *debug_pace_name(const DebugPace *pace) {
    if (pace->paused) {
        return "PAUSED";
    }
    return pace->slow ? "slow motion" : "running";
}

static bool step_key_pressed(const InputState *input) {
    for (int32_t action = ACT_DEBUG_STEP; action < ACT_COUNT; action++) {
        if (input_frame_pressed(input, (Action)action)) {
            return true;
        }
    }
    return false;
}

static void press_step_keys(InputState *input) {
    for (int32_t action = ACT_DEBUG_STEP; action < ACT_COUNT; action++) {
        if (input_frame_pressed(input, (Action)action)) {
            input_press_next_step(input, (Action)action);
        }
    }
}
