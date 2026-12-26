/* spring: a critically damped spring, the fastest that never swings past its target. */
#ifndef SPRING_H
#define SPRING_H
#include <math.h>

/* one step of the exact solution, so it is stable at any stiffness; on a steady way it trails its
 * target by 2 / omega seconds */
static inline void spring_step(float *value, float *rate, float target, float omega_per_s,
                               float dt_s) {
    const float decay = expf(-omega_per_s * dt_s), away = *value - target;
    const float pull = (*rate + omega_per_s * away) * dt_s;
    *value = target + (away + pull) * decay;
    *rate = (*rate - omega_per_s * pull) * decay;
}
#endif
