#include "check.h"

#include "stopwatch.h"

#define READS 1000

TEST(time_never_runs_backwards) {
    int64_t previous_ns = stopwatch_now_ns();
    int32_t backward_reads = 0;
    for (int32_t i = 0; i < READS; i++) {
        int64_t now_ns = stopwatch_now_ns();
        backward_reads += now_ns < previous_ns;
        previous_ns = now_ns;
    }
    CHECK_INT(backward_reads, 0);
}

TEST(elapsed_time_is_never_negative) {
    Stopwatch watch = stopwatch_start();
    CHECK(stopwatch_elapsed_us(watch) >= 0.0);
}
