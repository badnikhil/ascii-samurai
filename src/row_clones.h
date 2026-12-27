/* row_clones: for a function that is one loop over a row of cells. */
#ifndef ROW_CLONES_H
#define ROW_CLONES_H
/* PERF: the function is built twice and the loader takes the AVX2 copy where the CPU has it,
 * without -march=native in the Makefile; the bits are the same. What it gained stands where it is
 * used. */
#define ROW_CLONES __attribute__((target_clones("avx2", "default")))
#endif
