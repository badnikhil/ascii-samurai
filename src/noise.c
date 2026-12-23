#include "noise.h"

/* PERF: gcc -O2 vectorises a loop only when its trip count is a known
 * constant, so the row goes in blocks of 8 (one AVX2 vector of floats) with a
 * scalar tail; ROW_CLONES builds the function twice and the loader picks the
 * AVX2 copy when the CPU has it, without -march=native in the Makefile.
 * 14.9 -> 1.8 ns a sample (make bench, Ryzen 5 5500H, 2026-12-23); the baseline
 * copy alone gives 5.3 ns. */
#define ROW_BLOCK 8
#define ROW_CLONES __attribute__((target_clones("avx2", "default")))

ROW_CLONES void noise2_row(float *restrict out, int32_t count, NoiseRow row) {
    int32_t i = 0;
    for (; i + ROW_BLOCK <= count; i += ROW_BLOCK) {
        for (int32_t k = 0; k < ROW_BLOCK; k++) {
            out[i + k] = noise2(row.x0 + (float)(i + k) * row.dx, row.y, row.seed);
        }
    }
    for (; i < count; i++) {
        out[i] = noise2(row.x0 + (float)i * row.dx, row.y, row.seed);
    }
}
