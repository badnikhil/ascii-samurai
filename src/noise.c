#include "noise.h"

/* PERF: gcc -O2 vectorises a loop only when its trip count is a known
 * constant, so the rows go in blocks of 8 (one AVX2 vector of floats) with a
 * scalar tail; ROW_CLONES builds each function twice and the loader picks the
 * AVX2 copy when the CPU has it, without -march=native in the Makefile.
 * noise2_row 7.8 -> 1.2 ns a sample, fbm2_row x4 48 -> 7.3 ns (make bench,
 * Ryzen 5 5500H, 2026-12-23); the baseline copy alone gives 3.4 and 24 ns. */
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

ROW_CLONES void fbm2_row(float *restrict out, int32_t count, NoiseRow row, int32_t octaves) {
    int32_t i = 0;
    for (; i + ROW_BLOCK <= count; i += ROW_BLOCK) {
        for (int32_t k = 0; k < ROW_BLOCK; k++) {
            out[i + k] = fbm2(row.x0 + (float)(i + k) * row.dx, row.y, row.seed, octaves);
        }
    }
    for (; i < count; i++) {
        out[i] = fbm2(row.x0 + (float)i * row.dx, row.y, row.seed, octaves);
    }
}
