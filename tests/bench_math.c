#include "selftest.h"

#include <stdio.h>
#include <string.h>

#include "noise.h"
#include "platform.h"
#include "rng.h"

#define CALLS 1000000
#define POINTS 4096 /* scattered sample points, reused: 32 KB, stays in the L1 cache */
#define ROW_SAMPLES 1024
#define ROWS (CALLS / ROW_SAMPLES)
#define REPEATS 7 /* the best of these is reported: other processes only ever add time */
#define OCTAVES 4
#define SEED 7u
#define SPREAD_CELLS 500.0f
#define NS_PER_S 1e9
#define NOISE2_BUDGET_NS 6.0
#define FBM2_BUDGET_NS 25.0
#define FNV_OFFSET 2166136261u
#define FNV_PRIME 16777619u

typedef double (*TimedFn)(void);

static double time_noise2_scattered(void);
static double time_fbm2_scattered(void);
static double time_noise2_row(void);
static double time_fbm2_row(void);
static double time_noise2_loop_over_a_row(void);
static double time_hash_unit_lattice(void);
static double time_rng_gauss(void);
static double best_ns_per_call(TimedFn fn, double calls);
static NoiseRow bench_row(int32_t row);
static uint32_t output_bits(void);
static uint32_t fold_bits(uint32_t hash, const float *values, int32_t count);

/* file scope because a TimedFn takes no argument; one bench, one thread */
static float points[POINTS][2];
static float row_out[ROW_SAMPLES];
static float sink; /* keeps the timed sums alive */

void bench_math(void) {
    Rng r;
    rng_seed(&r, SEED);
    for (int32_t i = 0; i < POINTS; i++) {
        points[i][0] = rng_range(&r, -SPREAD_CELLS, SPREAD_CELLS);
        points[i][1] = rng_range(&r, -SPREAD_CELLS, SPREAD_CELLS);
    }
    double rows = (double)ROWS * ROW_SAMPLES;
    printf("  math noise2 x1e6, scattered points    %6.2f ns/call  (budget %.0f)\n",
           best_ns_per_call(time_noise2_scattered, CALLS), NOISE2_BUDGET_NS);
    printf("  math fbm2 x1e6, %d octaves, scattered  %6.2f ns/call  (budget %.0f)\n", OCTAVES,
           best_ns_per_call(time_fbm2_scattered, CALLS), FBM2_BUDGET_NS);
    printf("  math noise2 x1e6, inline loop per row %6.2f ns/sample\n",
           best_ns_per_call(time_noise2_loop_over_a_row, rows));
    printf("  math noise2_row x1e6, %d a row      %6.2f ns/sample\n", ROW_SAMPLES,
           best_ns_per_call(time_noise2_row, rows));
    printf("  math fbm2_row x1e6, %d octaves         %6.2f ns/sample\n", OCTAVES,
           best_ns_per_call(time_fbm2_row, rows));
    printf("  math hash_unit x1e6, lattice walk     %6.2f ns/call\n",
           best_ns_per_call(time_hash_unit_lattice, rows));
    printf("  math rng_gauss x1e6                   %6.2f ns/call\n",
           best_ns_per_call(time_rng_gauss, CALLS));
    printf("  math output bits %08x (equal in every build that keeps the float rules)%s\n",
           output_bits(), sink != sink ? " NaN" : "");
}

static double time_noise2_scattered(void) {
    double t0 = platform_seconds();
    float sum = 0;
    for (int32_t i = 0; i < CALLS; i++) {
        const float *p = points[i % POINTS];
        sum += noise2(p[0], p[1], SEED);
    }
    sink += sum;
    return platform_seconds() - t0;
}

static double time_fbm2_scattered(void) {
    double t0 = platform_seconds();
    float sum = 0;
    for (int32_t i = 0; i < CALLS; i++) {
        const float *p = points[i % POINTS];
        sum += fbm2(p[0], p[1], SEED, OCTAVES);
    }
    sink += sum;
    return platform_seconds() - t0;
}

static double time_noise2_row(void) {
    double t0 = platform_seconds();
    for (int32_t row = 0; row < ROWS; row++) {
        noise2_row(row_out, ROW_SAMPLES, bench_row(row));
        sink += row_out[row];
    }
    return platform_seconds() - t0;
}

static double time_fbm2_row(void) {
    double t0 = platform_seconds();
    for (int32_t row = 0; row < ROWS; row++) {
        fbm2_row(row_out, ROW_SAMPLES, bench_row(row), OCTAVES);
        sink += row_out[row];
    }
    return platform_seconds() - t0;
}

/* what a consumer gets without the row call: noise2 in its own loop over one y */
static double time_noise2_loop_over_a_row(void) {
    double t0 = platform_seconds();
    for (int32_t row = 0; row < ROWS; row++) {
        NoiseRow r = bench_row(row);
        for (int32_t i = 0; i < ROW_SAMPLES; i++) {
            row_out[i] = noise2(r.x0 + (float)i * r.dx, r.y, r.seed);
        }
        sink += row_out[row];
    }
    return platform_seconds() - t0;
}

static double time_hash_unit_lattice(void) {
    double t0 = platform_seconds();
    float sum = 0;
    for (int32_t iy = 0; iy < ROWS; iy++) {
        for (int32_t ix = 0; ix < ROW_SAMPLES; ix++) {
            sum += hash_unit(ix, iy, SEED);
        }
    }
    sink += sum;
    return platform_seconds() - t0;
}

static double time_rng_gauss(void) {
    Rng r;
    rng_seed(&r, SEED);
    double t0 = platform_seconds();
    float sum = 0;
    for (int32_t i = 0; i < CALLS; i++) {
        sum += rng_gauss(&r);
    }
    sink += sum;
    return platform_seconds() - t0;
}

static double best_ns_per_call(TimedFn fn, double calls) {
    double best_s = fn();
    for (int32_t i = 1; i < REPEATS; i++) {
        double s = fn();
        best_s = s < best_s ? s : best_s;
    }
    return best_s * NS_PER_S / calls;
}

static NoiseRow bench_row(int32_t row) {
    return (NoiseRow){ -40.0f, (float)row * 0.13f, 0.11f, SEED };
}

/* FNV-1a over the raw bits of 64 rows of both row functions and of the
 * scattered scalar calls: compare the printed value between two builds */
static uint32_t output_bits(void) {
    uint32_t hash = FNV_OFFSET;
    for (int32_t row = 0; row < 64; row++) {
        noise2_row(row_out, ROW_SAMPLES, bench_row(row));
        hash = fold_bits(hash, row_out, ROW_SAMPLES);
        fbm2_row(row_out, ROW_SAMPLES, bench_row(row), OCTAVES);
        hash = fold_bits(hash, row_out, ROW_SAMPLES);
    }
    for (int32_t i = 0; i < POINTS; i++) {
        float values[2] = { noise2(points[i][0], points[i][1], SEED),
                            fbm2(points[i][0], points[i][1], SEED, OCTAVES) };
        hash = fold_bits(hash, values, 2);
    }
    return hash;
}

static uint32_t fold_bits(uint32_t hash, const float *values, int32_t count) {
    for (int32_t i = 0; i < count; i++) {
        uint32_t bits;
        memcpy(&bits, &values[i], sizeof bits);
        hash = (hash ^ bits) * FNV_PRIME;
    }
    return hash;
}
