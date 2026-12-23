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

static int compare_u32(const void *a, const void *b);
static uint32_t flipped_hash(const uint32_t *in, int32_t bit);
static double neighbour_correlation(int32_t dx, int32_t dy, uint32_t salt_step);

TEST(hash_u32_mix_is_one_to_one) {
    /* the multipliers are odd, so each multiply can be undone */
    CHECK(HASH_MIX_MUL_1 & 1u);
    CHECK(HASH_MIX_MUL_2 & 1u);
    CHECK(HASH_SALT_MUL & 1u);
    /* hash_u32 maps 0 to 0 (rng_seed relies on knowing this) */
    CHECK(hash_u32(0) == 0);
    uint32_t *seen = malloc(2 * DISTINCT_COUNT * sizeof *seen);
    REQUIRE(seen);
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
    /* 65536 consecutive inputs, and one lattice row, give 65536 different hashes */
    CHECK(distinct);
    free(seen);
}

/* Every world is built from these numbers and a save stores only what changed since. If one of
 * them moves, old saves open on a different world: that is never a value to re-record lightly. */
TEST(recorded_hashes_have_not_changed) {
    CHECK_GOLDEN("hash_u32_1", hash_u32(1u));
    CHECK_GOLDEN("hash2_salted", hash2_u32(3, -5, SALT));
    CHECK_GOLDEN("hash2_far", hash2_u32(-123456, 654321, 7u));
}

TEST(hash2_avalanche_is_half_the_bits) {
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
    /* hash2_u32: a flipped input bit flips 16 output bits on average */
    CHECK_NEAR(total / INPUT_BITS, AVALANCHE_IDEAL_BITS, AVALANCHE_MEAN_TOLERANCE);
    /* hash2_u32: every one of the 96 input bits does so */
    CHECK(worst < AVALANCHE_BIT_TOLERANCE);
}

TEST(hash2_arguments_are_not_interchangeable) {
    int32_t same_swapped = 0, same_salt_as_x = 0;
    for (int32_t i = 1; i < 1000; i++) {
        same_swapped += hash2_u32(i, -i, SALT) == hash2_u32(-i, i, SALT);
        same_salt_as_x += hash2_u32(i, 0, 0) == hash2_u32(0, 0, (uint32_t)i);
    }
    /* hash2_u32(x, y) differs from hash2_u32(y, x) */
    CHECK(same_swapped == 0);
    /* the salt is not just another coordinate */
    CHECK(same_salt_as_x == 0);
    /* negative cells are their own cells */
    CHECK(hash2_u32(-1, -1, SALT) != hash2_u32(1, 1, SALT));
    /* the extreme cells are ordinary cells */
    CHECK(hash2_u32(INT32_MIN, INT32_MAX, UINT32_MAX) !=
          hash2_u32(INT32_MAX, INT32_MIN, UINT32_MAX));
}

TEST(unit_from_u32_range_and_grid) {
    CHECK(unit_from_u32(0) == 0);
    /* all bits set stays below 1 */
    CHECK(unit_from_u32(UINT32_MAX) == UNIT_MAX);
    CHECK(UNIT_MAX < 1.0f);
    /* the low 8 bits are not used */
    CHECK(unit_from_u32(0xFFu) == 0);
    /* the value is the top 24 bits times UNIT_STEP */
    CHECK(unit_from_u32(0x80000000u) == 0.5f);
    CHECK(unit_from_u32(0x100u) == UNIT_STEP);
    bool on_grid = true, in_range = true;
    for (int32_t i = 0; i < 10000; i++) {
        float u = hash_unit(i, -i, SALT), steps = u / UNIT_STEP;
        on_grid = on_grid && steps == floorf(steps);
        in_range = in_range && u >= 0 && u <= UNIT_MAX;
    }
    /* hash_unit is always a whole number of UNIT_STEPs */
    CHECK(on_grid);
    CHECK(in_range);
}

TEST(hash_unit_is_uniform_on_a_lattice) {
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
    CHECK_NEAR(moments_mean(&m), 0.5, 0.003);
    CHECK_NEAR(moments_variance(&m) * 12, 1, 0.02);
    /* hash_unit fills 16 equal buckets evenly */
    CHECK(chi_square < CHI_SQUARE_LIMIT);
}

TEST(hash_unit_neighbours_are_uncorrelated) {
    CHECK_NEAR(neighbour_correlation(1, 0, 0), 0, 0.01);
    CHECK_NEAR(neighbour_correlation(0, 1, 0), 0, 0.01);
    CHECK_NEAR(neighbour_correlation(1, 1, 0), 0, 0.01);
    CHECK_NEAR(neighbour_correlation(0, 0, 1), 0, 0.01);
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
