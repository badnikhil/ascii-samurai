#include "test_math.h"

#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>

#include "check.h"
#include "hash.h"
#include "stats.h"

#define INPUT_BITS 96 /* ix, iy and salt */
#define AVALANCHE_SAMPLES 4000
#define AVALANCHE_IDEAL_BITS 16.0
#define AVALANCHE_BIT_TOLERANCE 0.25  /* per input bit: 5 standard errors at 4000 samples */
#define AVALANCHE_MEAN_TOLERANCE 0.05 /* over all 96 input bits */
#define LATTICE_HALF 256 /* the lattice checks cover [-256, 256)^2, negatives included */
#define BUCKETS 16
#define CHI_SQUARE_LIMIT 37.7 /* 15 degrees of freedom, 0.1 % tail */
#define DISTINCT_COUNT 65536
#define SALT 0xC0FFEEu

static int32_t test_hash_u32_mix_is_one_to_one(void);
static int32_t test_hash2_avalanche_is_half_the_bits(void);
static int32_t test_hash2_arguments_are_not_interchangeable(void);
static int32_t test_unit_from_u32_range_and_grid(void);
static int32_t test_hash_unit_is_uniform_on_a_lattice(void);
static int32_t test_hash_unit_neighbours_are_uncorrelated(void);
static int compare_u32(const void *a, const void *b);
static uint32_t flipped_hash(const uint32_t *in, int32_t bit);
static double neighbour_correlation(int32_t dx, int32_t dy, uint32_t salt_step);

int32_t test_hash_run(void) {
    return test_hash_u32_mix_is_one_to_one() + test_hash2_avalanche_is_half_the_bits() +
           test_hash2_arguments_are_not_interchangeable() + test_unit_from_u32_range_and_grid() +
           test_hash_unit_is_uniform_on_a_lattice() + test_hash_unit_neighbours_are_uncorrelated();
}

static int32_t test_hash_u32_mix_is_one_to_one(void) {
    int32_t failures = 0;
    CHECK((HASH_MIX_MUL_1 & 1u) && (HASH_MIX_MUL_2 & 1u) && (HASH_SALT_MUL & 1u),
          "the multipliers are odd, so each multiply can be undone");
    CHECK(hash_u32(0) == 0, "hash_u32 maps 0 to 0 (rng_seed relies on knowing this)");
    uint32_t *seen = malloc(2 * DISTINCT_COUNT * sizeof *seen);
    if (!seen) {
        CHECK(false, "test_hash: cannot allocate the scratch array");
        return failures;
    }
    for (uint32_t i = 0; i < DISTINCT_COUNT; i++) {
        seen[i] = hash_u32(i);
        seen[DISTINCT_COUNT + i] = hash2_u32((int32_t)i - DISTINCT_COUNT / 2, 3, SALT);
    }
    qsort(seen, DISTINCT_COUNT, sizeof *seen, compare_u32);
    qsort(seen + DISTINCT_COUNT, DISTINCT_COUNT, sizeof *seen, compare_u32);
    bool distinct = true;
    for (uint32_t i = 1; i < DISTINCT_COUNT; i++) {
        distinct = distinct && seen[i] != seen[i - 1] &&
                   seen[DISTINCT_COUNT + i] != seen[DISTINCT_COUNT + i - 1];
    }
    CHECK(distinct, "65536 consecutive inputs, and one lattice row, give 65536 different hashes");
    free(seen);
    return failures;
}

static int32_t test_hash2_avalanche_is_half_the_bits(void) {
    int32_t failures = 0;
    double worst = 0, total = 0;
    for (int32_t bit = 0; bit < INPUT_BITS; bit++) {
        double flips = 0;
        for (int32_t n = 0; n < AVALANCHE_SAMPLES; n++) {
            /* odd samples are small lattice-like inputs, even ones use all 32 bits */
            uint32_t mask = (n & 1) ? 0x3FFu : 0xFFFFFFFFu;
            uint32_t in[3] = { hash_u32((uint32_t)n * 3u + 1u) & mask,
                               hash_u32((uint32_t)n * 3u + 2u) & mask,
                               hash_u32((uint32_t)n * 3u + 3u) & mask };
            uint32_t changed =
                hash2_u32((int32_t)in[0], (int32_t)in[1], in[2]) ^ flipped_hash(in, bit);
            flips += __builtin_popcount(changed);
        }
        double mean_flips = flips / AVALANCHE_SAMPLES;
        double off = fabs(mean_flips - AVALANCHE_IDEAL_BITS);
        worst = off > worst ? off : worst;
        total += mean_flips;
    }
    printf("  hash2_u32 avalanche: one flipped input bit flips %.3f of 32 output bits "
           "(worst input bit off by %.3f)\n",
           total / INPUT_BITS, worst);
    CHECK(fabs(total / INPUT_BITS - AVALANCHE_IDEAL_BITS) < AVALANCHE_MEAN_TOLERANCE,
          "hash2_u32: a flipped input bit flips 16 output bits on average");
    CHECK(worst < AVALANCHE_BIT_TOLERANCE, "hash2_u32: every one of the 96 input bits does so");
    return failures;
}

static int32_t test_hash2_arguments_are_not_interchangeable(void) {
    int32_t failures = 0;
    int32_t same_swapped = 0, same_salt_as_x = 0;
    for (int32_t i = 1; i < 1000; i++) {
        same_swapped += hash2_u32(i, -i, SALT) == hash2_u32(-i, i, SALT);
        same_salt_as_x += hash2_u32(i, 0, 0) == hash2_u32(0, 0, (uint32_t)i);
    }
    CHECK(same_swapped == 0, "hash2_u32(x, y) differs from hash2_u32(y, x)");
    CHECK(same_salt_as_x == 0, "the salt is not just another coordinate");
    CHECK(hash2_u32(-1, -1, SALT) != hash2_u32(1, 1, SALT), "negative cells are their own cells");
    CHECK(hash2_u32(INT32_MIN, INT32_MAX, UINT32_MAX) !=
              hash2_u32(INT32_MAX, INT32_MIN, UINT32_MAX),
          "the extreme cells are ordinary cells");
    return failures;
}

static int32_t test_unit_from_u32_range_and_grid(void) {
    int32_t failures = 0;
    CHECK(unit_from_u32(0) == 0, "all bits clear gives 0");
    CHECK(unit_from_u32(UINT32_MAX) == UNIT_MAX && UNIT_MAX < 1.0f, "all bits set stays below 1");
    CHECK(unit_from_u32(0xFFu) == 0, "the low 8 bits are not used");
    CHECK(unit_from_u32(0x80000000u) == 0.5f && unit_from_u32(0x100u) == UNIT_STEP,
          "the value is the top 24 bits times UNIT_STEP");
    bool on_grid = true, in_range = true;
    for (int32_t i = 0; i < 10000; i++) {
        float u = hash_unit(i, -i, SALT), steps = u / UNIT_STEP;
        on_grid = on_grid && steps == floorf(steps);
        in_range = in_range && u >= 0 && u <= UNIT_MAX;
    }
    CHECK(on_grid, "hash_unit is always a whole number of UNIT_STEPs");
    CHECK(in_range, "hash_unit stays in [0, UNIT_MAX]");
    return failures;
}

static int32_t test_hash_unit_is_uniform_on_a_lattice(void) {
    int32_t failures = 0;
    Moments m = { 0 };
    double bucket[BUCKETS] = { 0 };
    for (int32_t iy = -LATTICE_HALF; iy < LATTICE_HALF; iy++) {
        for (int32_t ix = -LATTICE_HALF; ix < LATTICE_HALF; ix++) {
            float u = hash_unit(ix, iy, SALT);
            moments_add(&m, (double)u);
            bucket[(int32_t)(u * BUCKETS)] += 1;
        }
    }
    double expected = m.count / BUCKETS, chi_square = 0;
    for (int32_t b = 0; b < BUCKETS; b++) {
        chi_square += (bucket[b] - expected) * (bucket[b] - expected) / expected;
    }
    CHECK(fabs(moments_mean(&m) - 0.5) < 0.003, "hash_unit mean is 1/2");
    CHECK(fabs(moments_variance(&m) * 12 - 1) < 0.02, "hash_unit variance is 1/12");
    CHECK(chi_square < CHI_SQUARE_LIMIT, "hash_unit fills 16 equal buckets evenly");
    return failures;
}

static int32_t test_hash_unit_neighbours_are_uncorrelated(void) {
    int32_t failures = 0;
    CHECK(fabs(neighbour_correlation(1, 0, 0)) < 0.01, "east neighbour is uncorrelated");
    CHECK(fabs(neighbour_correlation(0, 1, 0)) < 0.01, "north neighbour is uncorrelated");
    CHECK(fabs(neighbour_correlation(1, 1, 0)) < 0.01, "diagonal neighbour is uncorrelated");
    CHECK(fabs(neighbour_correlation(0, 0, 1)) < 0.01, "the next salt is uncorrelated");
    return failures;
}

static int compare_u32(const void *a, const void *b) {
    uint32_t x = *(const uint32_t *)a, y = *(const uint32_t *)b;
    return (x > y) - (x < y);
}

/* the hash of the three inputs with one of their 96 bits flipped */
static uint32_t flipped_hash(const uint32_t *in, int32_t bit) {
    uint32_t flipped[3] = { in[0], in[1], in[2] };
    flipped[bit / 32] ^= 1u << (bit % 32);
    return hash2_u32((int32_t)flipped[0], (int32_t)flipped[1], flipped[2]);
}

static double neighbour_correlation(int32_t dx, int32_t dy, uint32_t salt_step) {
    Correlation c = { 0 };
    for (int32_t iy = -LATTICE_HALF; iy < LATTICE_HALF; iy++) {
        for (int32_t ix = -LATTICE_HALF; ix < LATTICE_HALF; ix++) {
            correlation_add(&c, (double)hash_unit(ix, iy, SALT),
                            (double)hash_unit(ix + dx, iy + dy, SALT + salt_step));
        }
    }
    return correlation_r(&c);
}
