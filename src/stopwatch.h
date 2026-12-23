/* stopwatch: monotonic wall time, for timing a system from outside it (the bench, the
 * frame-time HUD). Read it at system boundaries only, never per cell; the simulation
 * itself never reads a clock. */
#ifndef STOPWATCH_H
#define STOPWATCH_H
#include <stdint.h>
#include <time.h>

#define NS_PER_S INT64_C(1000000000)
#define US_PER_NS 1e-3
#define MS_PER_S 1e3

typedef struct {
    int64_t start_ns;
} Stopwatch;

static inline int64_t stopwatch_now_ns(void) {
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (int64_t)now.tv_sec * NS_PER_S + (int64_t)now.tv_nsec;
}

static inline Stopwatch stopwatch_start(void) {
    return (Stopwatch){ stopwatch_now_ns() };
}

static inline double stopwatch_elapsed_us(Stopwatch watch) {
    return (double)(stopwatch_now_ns() - watch.start_ns) * US_PER_NS;
}
#endif
