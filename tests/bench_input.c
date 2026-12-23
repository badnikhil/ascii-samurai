/* One simulation step's input: every action's edge queue, the move, the aim and the charge. */
#include "bench.h"

#include "input.h"
#include "timestep.h"

#define INPUT_STEP_BUDGET_US 1.0

BENCH(input_take_step, "input_take_step (an edge every step)", BENCH_PART, INPUT_STEP_BUDGET_US) {
    InputConfig config;
    input_config_defaults(&config);
    InputState *state = input_create(&config);
    if (!state) {
        return; /* timed nothing: the run fails */
    }
    Input in;
    bool is_down = false;
    while (bench_next_frame(bench)) {
        is_down = !is_down;
        if (is_down) {
            input_key_down(state, KEY_SPACE);
        } else {
            input_key_up(state, KEY_SPACE);
        }
        bench_begin(bench);
        input_take_step(state, SIM_DT_S, &in);
        bench_end(bench);
    }
    input_destroy(state);
}
