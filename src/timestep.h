/* timestep: the fixed-step accumulator of the frame loop, kept pure so it can be tested. The sim
 * advances in whole SIM_DT_S steps; the remainder gives the render interpolation alpha. The
 * accumulator is clamped so a slow frame cannot snowball into a spiral of steps. */
#ifndef TIMESTEP_H
#define TIMESTEP_H
#include <stdint.h>

#define SIM_HZ 60
#define SIM_DT_S (1.0f / SIM_HZ)
#define MAX_STEPS_PER_FRAME 4

typedef struct {
    double accumulator_s;
} Timestep;

/* adds a frame's elapsed time; returns how many sim steps to run now (0..MAX_STEPS_PER_FRAME) */
static inline int32_t timestep_advance(Timestep *t, double elapsed_s) {
    const double step_s = SIM_DT_S, cap_s = MAX_STEPS_PER_FRAME * step_s;
    t->accumulator_s += elapsed_s;
    if (t->accumulator_s > cap_s) {
        t->accumulator_s = cap_s;
    }
    int32_t steps = (int32_t)(t->accumulator_s / step_s);
    t->accumulator_s -= steps * step_s;
    return steps;
}

/* where between the previous and the current step the display frame falls, 0..1 */
static inline float timestep_alpha(const Timestep *t) {
    return (float)(t->accumulator_s / (double)SIM_DT_S);
}
#endif
