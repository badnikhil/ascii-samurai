/* wind_fixture: a wind held at one mean, the start of most wind tests. */
#ifndef WIND_FIXTURE_H
#define WIND_FIXTURE_H
#include <math.h>
#include <stdint.h>

#include "wind.h"

static const Vec2 CENTRE_M = { 37.0f, 91.0f }; /* not on a node */

static inline void start_held(WindField *wind, uint32_t seed, Vec2 mean_mps) {
    wind_init(wind, seed, CENTRE_M, 0);
    wind_set_mean(wind, mean_mps);
    wind_step(wind, CENTRE_M, 0, 0);
}

static inline void step_for(WindField *wind, float seconds, float dt_s) {
    int32_t steps = (int32_t)lroundf(seconds / dt_s);
    for (int32_t i = 0; i < steps; i++) {
        wind_step(wind, CENTRE_M, 0, dt_s);
    }
}
#endif
