/* bench: `make bench` times each hot system over a fixed scene and script and prints its
 * mean and worst case beside its budget, then the frame total against 4 ms.
 *
 * A module's bench lines are one file, tests/bench_<module>.c, found by its name:
 *
 *     #include "bench.h"
 *
 *     BENCH(grass_step, "grass_step (meadow 64x48 m)", BENCH_SIM, 300) {
 *         Meadow meadow = ...;                  build the fixed scene, fixed seed
 *         while (bench_next_frame(bench)) {     warm-up frames, then the measured ones
 *             ...                               untimed: the script, what the system reads
 *             bench_begin(bench);
 *             grass_step(&meadow.grass, ...);   timed: the system and nothing else
 *             bench_end(bench);
 *         }
 *         ...                                   free the scene
 *     }
 *
 * The group says which frame total the line counts towards; the budget is the line's
 * share from its task, in microseconds. One timed scope per frame. */
#ifndef BENCH_H
#define BENCH_H
#include <stdbool.h>
#include <stdint.h>

#include "stopwatch.h"

#define BENCH_WARMUP_FRAMES 60 /* caches, page faults and the branch predictor settle */
#define BENCH_MEASURED_FRAMES 600
#define BENCH_NO_BUDGET 0.0 /* a line whose task has not been given a share yet */
#define BENCH_NOTE_CHARS 96

typedef enum {
    BENCH_SIM,          /* per 60 Hz step; in both frame totals */
    BENCH_DRAW_TOPDOWN, /* per display frame in the top-down view */
    BENCH_DRAW_SIDE,    /* per display frame in the side view */
    BENCH_SUBMIT,       /* CPU time to hand the grids to the GPU; in both frame totals */
    BENCH_GPU,          /* GPU time, printed beside the CPU total */
    BENCH_OFF_FRAME,    /* not in the frame: start-up work, save and load, micro-benchmarks */
    BENCH_GROUP_COUNT
} BenchGroup;

typedef struct Bench Bench;
struct Bench {
    const char *name;
    BenchGroup group;
    double budget_us;
    void (*run)(Bench *bench);
    const char *file;
    int32_t line;
    Bench *next; /* set by bench_register */
    int32_t frame, samples;
    Stopwatch scope;
    double sum_us, worst_us;
    const char *skip_reason;
    char note[BENCH_NOTE_CHARS]; /* printed after the row */
};

/* the name is the system's own (grass_step); the generated functions are prefixed, so it
 * cannot collide with the function under test */
#define BENCH(id, label, in_group, share_us)                             \
    static void bench_body_##id(Bench *bench);                           \
    static Bench bench_line_##id = { .name = label,                      \
                                     .group = in_group,                  \
                                     .budget_us = share_us,              \
                                     .run = bench_body_##id,             \
                                     .file = __FILE__,                   \
                                     .line = __LINE__ };                 \
    __attribute__((constructor)) static void bench_register_##id(void) { \
        bench_register(&bench_line_##id);                                \
    }                                                                    \
    static void bench_body_##id(Bench *bench)

void bench_register(Bench *bench);
void bench_skip(Bench *bench, const char *reason); /* the line cannot run here (no display) */
void bench_note(Bench *bench, const char *text);   /* what it ran on: the GL renderer */

static inline bool bench_next_frame(Bench *bench) {
    return bench->frame++ < BENCH_WARMUP_FRAMES + BENCH_MEASURED_FRAMES;
}

/* for a time the bench did not measure itself: the GPU's own timer */
static inline void bench_sample_us(Bench *bench, double sample_us) {
    if (bench->frame > BENCH_WARMUP_FRAMES) {
        bench->sum_us += sample_us;
        bench->worst_us = sample_us > bench->worst_us ? sample_us : bench->worst_us;
        bench->samples++;
    }
}

static inline void bench_begin(Bench *bench) {
    bench->scope = stopwatch_start();
}

static inline void bench_end(Bench *bench) {
    bench_sample_us(bench, stopwatch_elapsed_us(bench->scope));
}
#endif
