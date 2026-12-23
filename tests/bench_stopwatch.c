/* What the timing itself costs: every timed scope of the bench and of the frame-time HUD
 * pays this once. */
#include "bench.h"

#define EMPTY_SCOPE_BUDGET_US 0.1

BENCH(stopwatch_empty_scope, "stopwatch empty scope", BENCH_OFF_FRAME, EMPTY_SCOPE_BUDGET_US) {
    while (bench_next_frame(bench)) {
        bench_begin(bench);
        bench_end(bench);
    }
}
