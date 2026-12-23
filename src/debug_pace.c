#include "debug_pace.h"

static bool press_step_keys(InputState *input);

int32_t debug_pace_steps(DebugPace *pace, InputState *input, Timestep *timestep, double elapsed_s) {
    pace->paused ^= input_frame_pressed(input, ACT_DEBUG_PAUSE);
    pace->slow ^= input_frame_pressed(input, ACT_DEBUG_SLOW);
    if (!pace->paused) {
        return timestep_advance(timestep, pace->slow ? elapsed_s * DEBUG_SLOW_MOTION : elapsed_s);
    }
    if (press_step_keys(input)) {
        return 1;
    }
    input_forget_taps(input);
    return 0;
}

const char *debug_pace_name(const DebugPace *pace) {
    if (pace->paused) {
        return "PAUSED";
    }
    return pace->slow ? "slow motion" : "running";
}

/* hands this frame's debug keys to the next step; false when there are none */
static bool press_step_keys(InputState *input) {
    bool any = false;
    for (int32_t action = ACT_DEBUG_STEP; action < ACT_COUNT; action++) {
        if (input_frame_pressed(input, (Action)action)) {
            input_press_next_step(input, (Action)action);
            any = true;
        }
    }
    return any;
}
