/* The sim root by itself: flat ground, no bodies, idle input. */
#include "bench.h"

#include "sim.h"

#define BENCH_SEED 7u
#define BATCH_STEPS 1000          /* one step is shorter than reading the clock */
#define EMPTY_STEP_BUDGET_US 50.0 /* clock and bodies 5, wind 45 */

BENCH(sim_step, "1000 x sim_step (empty world)", BENCH_OFF_FRAME,
      BATCH_STEPS *EMPTY_STEP_BUDGET_US) {
    Sim sim;
    Input idle = { 0 };
    if (!sim_init(&sim, &(SimConfig){ .seed = BENCH_SEED })) {
        return; /* timed nothing: the run fails */
    }
    while (bench_next_frame(bench)) {
        bench_begin(bench);
        for (int32_t i = 0; i < BATCH_STEPS; i++) {
            sim_step(&sim, &idle);
        }
        bench_end(bench);
    }
    sim_shutdown(&sim);
}

BENCH(sim_hash, "sim_hash (128x128 posts)", BENCH_OFF_FRAME, BENCH_NO_BUDGET) {
    Sim sim;
    if (!sim_init(&sim, &(SimConfig){ .seed = BENCH_SEED })) {
        return; /* timed nothing: the run fails */
    }
    while (bench_next_frame(bench)) {
        bench_begin(bench);
        uint32_t hash = sim_hash(&sim);
        bench_keep(&hash);
        bench_end(bench);
    }
    sim_shutdown(&sim);
}
