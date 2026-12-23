/* The math kit's inner loops, 10 000 samples a frame: the mean in ms times 100 is the cost
 * of one sample in ns. Micro-benchmarks, so none of them is part of the frame total. */
#include "bench.h"

#include "noise.h"
#include "rng.h"

#define SAMPLES 10000
#define ROW_SAMPLES 1000
#define ROWS (SAMPLES / ROW_SAMPLES)
#define OCTAVES 4
#define SEED 7u
#define SPREAD_CELLS 500.0f
#define NOISE_ROW_BUDGET_US 60.0 /* 6 ns a sample */

typedef struct {
    float x[SAMPLES], y[SAMPLES];
} Points;

static void scatter(Points *points);
static NoiseRow bench_row(int32_t row);

BENCH(noise2_points, "noise2 x10000, points in arrays", BENCH_OFF_FRAME, BENCH_NO_BUDGET) {
    Points points;
    scatter(&points);
    while (bench_next_frame(bench)) {
        float sum = 0;
        bench_begin(bench);
        for (int32_t i = 0; i < SAMPLES; i++) {
            sum += noise2(points.x[i], points.y[i], SEED);
        }
        bench_keep(&sum);
        bench_end(bench);
    }
}

BENCH(fbm2_points, "fbm2 x10000, 4 octaves, arrays", BENCH_OFF_FRAME, BENCH_NO_BUDGET) {
    Points points;
    scatter(&points);
    while (bench_next_frame(bench)) {
        float sum = 0;
        bench_begin(bench);
        for (int32_t i = 0; i < SAMPLES; i++) {
            sum += fbm2(points.x[i], points.y[i], SEED, OCTAVES);
        }
        bench_keep(&sum);
        bench_end(bench);
    }
}

BENCH(noise2_row, "noise2_row x10000, 1000 a row", BENCH_OFF_FRAME, NOISE_ROW_BUDGET_US) {
    float out[ROW_SAMPLES];
    while (bench_next_frame(bench)) {
        bench_begin(bench);
        for (int32_t row = 0; row < ROWS; row++) {
            noise2_row(out, ROW_SAMPLES, bench_row(row));
            bench_keep(out);
        }
        bench_end(bench);
    }
}

/* what a caller gets without the row call: noise2 in its own loop over one y */
BENCH(noise2_loop, "noise2 x10000, inline loop per row", BENCH_OFF_FRAME, BENCH_NO_BUDGET) {
    float out[ROW_SAMPLES];
    while (bench_next_frame(bench)) {
        bench_begin(bench);
        for (int32_t row = 0; row < ROWS; row++) {
            NoiseRow r = bench_row(row);
            for (int32_t i = 0; i < ROW_SAMPLES; i++) {
                out[i] = noise2(r.x0 + (float)i * r.dx, r.y, r.seed);
            }
            bench_keep(out);
        }
        bench_end(bench);
    }
}

BENCH(hash_unit, "hash_unit x10000, lattice walk", BENCH_OFF_FRAME, BENCH_NO_BUDGET) {
    while (bench_next_frame(bench)) {
        float sum = 0;
        bench_begin(bench);
        for (int32_t iy = 0; iy < ROWS; iy++) {
            for (int32_t ix = 0; ix < ROW_SAMPLES; ix++) {
                sum += hash_unit(ix, iy, SEED);
            }
        }
        bench_keep(&sum);
        bench_end(bench);
    }
}

static void scatter(Points *points) {
    Rng rng;
    rng_seed(&rng, SEED);
    for (int32_t i = 0; i < SAMPLES; i++) {
        points->x[i] = rng_range(&rng, -SPREAD_CELLS, SPREAD_CELLS);
        points->y[i] = rng_range(&rng, -SPREAD_CELLS, SPREAD_CELLS);
    }
}

static NoiseRow bench_row(int32_t row) {
    return (NoiseRow){ -40.0f, (float)row * 0.13f, 0.11f, SEED };
}
