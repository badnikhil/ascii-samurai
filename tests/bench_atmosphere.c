/* The state of the air: one step, and what a jump of the clock costs. */
#include "bench.h"

#include "atmosphere.h"
#include "clock.h"

#define STEP_BUDGET_US 2.0
#define SETTLE_BUDGET_US 100.0

BENCH(atmosphere_step, "atmosphere_step", BENCH_PART, STEP_BUDGET_US) {
    Atmosphere air;
    atmosphere_init(&air, &(AtmosphereConfig){ 7, 1 }, 171);
    int32_t second = 0;
    while (bench_next_frame(bench)) {
        second++;
        bench_begin(bench);
        atmosphere_step(&air, 171 + second / CLOCK_DAY_S, 1.0f / 60);
        bench_end(bench);
    }
    bench_keep(&air);
}

BENCH(atmosphere_settle, "atmosphere after a jump", BENCH_OFF_FRAME, SETTLE_BUDGET_US) {
    Atmosphere air;
    atmosphere_init(&air, &(AtmosphereConfig){ 7, 1 }, 171);
    int32_t day = 0;
    while (bench_next_frame(bench)) {
        day++;
        bench_begin(bench);
        atmosphere_settle(&air, day + 0.4);
        bench_end(bench);
    }
    bench_keep(&air);
}
