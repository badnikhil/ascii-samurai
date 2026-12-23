#include "test_math.h"

#include <math.h>
#include <stdbool.h>
#include <stdio.h>

#include "check.h"
#include "rng.h"
#include "stats.h"

#define DRAWS 1000000
#define SEED_SWEEP 100000
#define CORRELATION_DRAWS 200000
#define DEAD_SEED_OF_OLD_SEEDING 4050964655u /* seed * 2654435761 + 1 == 0 */
#define WORLD_SEED 7u

static int32_t test_rng_seed_never_gives_a_dead_generator(void);
static int32_t test_rng_stream_seeds_are_nonzero_and_distinct(void);
static int32_t test_rng_streams_are_uncorrelated(void);
static int32_t test_rng_unit_mean_and_variance(void);
static int32_t test_rng_range_stays_inside(void);
static int32_t test_rng_range_rounding_at_the_top(void);
static bool generator_runs(uint32_t seed);
static double stream_correlation(uint32_t seed_a, uint32_t seed_b);

int32_t test_rng_run(void) {
    return test_rng_seed_never_gives_a_dead_generator() +
           test_rng_stream_seeds_are_nonzero_and_distinct() + test_rng_streams_are_uncorrelated() +
           test_rng_unit_mean_and_variance() + test_rng_range_stays_inside() +
           test_rng_range_rounding_at_the_top();
}

static int32_t test_rng_seed_never_gives_a_dead_generator(void) {
    int32_t failures = 0;
    const uint32_t problem_seeds[] = { 0u,
                                       1u,
                                       DEAD_SEED_OF_OLD_SEEDING,
                                       DEAD_SEED_OF_OLD_SEEDING - 1u,
                                       DEAD_SEED_OF_OLD_SEEDING + 1u,
                                       0x7FFFFFFFu,
                                       0x80000000u,
                                       UINT32_MAX,
                                       RNG_NONZERO_STATE };
    bool problem_seeds_run = true, sweep_runs = true;
    for (uint32_t i = 0; i < sizeof problem_seeds / sizeof problem_seeds[0]; i++) {
        problem_seeds_run = problem_seeds_run && generator_runs(problem_seeds[i]);
    }
    for (uint32_t i = 0; i < SEED_SWEEP; i++) {
        sweep_runs = sweep_runs && generator_runs(i) &&
                     generator_runs(DEAD_SEED_OF_OLD_SEEDING - SEED_SWEEP / 2 + i) &&
                     generator_runs(rng_stream_seed(i, RNG_STREAM_WORLD));
    }
    CHECK(problem_seeds_run, "seeds 0, 4050964655, their neighbours and the extremes all run");
    CHECK(sweep_runs, "100000 seeds from 0, around 4050964655, and as stream seeds all run");
    return failures;
}

static int32_t test_rng_stream_seeds_are_nonzero_and_distinct(void) {
    int32_t failures = 0;
    bool nonzero = true, distinct = true;
    for (uint32_t world_seed = 0; world_seed < SEED_SWEEP; world_seed++) {
        for (int32_t a = 0; a < RNG_STREAM_COUNT; a++) {
            uint32_t seed_a = rng_stream_seed(world_seed, (RngStream)a);
            nonzero = nonzero && seed_a != 0;
            for (int32_t b = a + 1; b < RNG_STREAM_COUNT; b++) {
                distinct = distinct && seed_a != rng_stream_seed(world_seed, (RngStream)b);
            }
        }
    }
    CHECK(nonzero, "no stream seed is zero for 100000 world seeds");
    CHECK(distinct, "the streams of one world seed all have different seeds");
    CHECK(rng_stream_seed(WORLD_SEED, RNG_STREAM_WIND) != rng_stream_seed(8u, RNG_STREAM_WIND),
          "another world seed gives another stream seed");
    CHECK(rng_nonzero(0) == RNG_NONZERO_STATE && rng_nonzero(5) == 5, "only zero is replaced");
    return failures;
}

static int32_t test_rng_streams_are_uncorrelated(void) {
    int32_t failures = 0;
    double worst = 0;
    for (int32_t a = 0; a < RNG_STREAM_COUNT; a++) {
        for (int32_t b = a + 1; b < RNG_STREAM_COUNT; b++) {
            double r = stream_correlation(rng_stream_seed(WORLD_SEED, (RngStream)a),
                                          rng_stream_seed(WORLD_SEED, (RngStream)b));
            worst = fabs(r) > worst ? fabs(r) : worst;
        }
    }
    CHECK(worst < 0.01, "every pair of streams of one world seed has |r| < 0.01");
    double across_worlds = stream_correlation(rng_stream_seed(WORLD_SEED, RNG_STREAM_GRASS),
                                              rng_stream_seed(WORLD_SEED + 1, RNG_STREAM_GRASS));
    CHECK(fabs(across_worlds) < 0.01, "one stream under two world seeds has |r| < 0.01");
    CHECK(fabs(stream_correlation(1u, 2u)) < 0.01, "plain seeds 1 and 2 have |r| < 0.01");
    return failures;
}

static int32_t test_rng_unit_mean_and_variance(void) {
    int32_t failures = 0;
    Rng r;
    rng_seed(&r, rng_stream_seed(WORLD_SEED, RNG_STREAM_WORLD));
    Moments m = { 0 };
    for (int32_t i = 0; i < DRAWS; i++) {
        moments_add(&m, (double)rng_unit(&r));
    }
    printf("  rng_unit: mean %.5f (0.5), variance %.5f (%.5f) over %d draws\n", moments_mean(&m),
           moments_variance(&m), 1.0 / 12, DRAWS);
    CHECK(fabs(moments_mean(&m) - 0.5) < 0.005, "rng_unit mean is 0.5 +/- 0.005");
    CHECK(fabs(moments_variance(&m) * 12 - 1) < 0.02, "rng_unit variance is 1/12 +/- 2 %");
    CHECK(m.min >= 0 && m.max <= (double)UNIT_MAX, "rng_unit stays in [0, 1)");
    CHECK(m.min < 1e-4 && m.max > 1 - 1e-4, "rng_unit reaches both ends of its range");
    return failures;
}

static int32_t test_rng_range_stays_inside(void) {
    int32_t failures = 0;
    Rng r;
    rng_seed(&r, 11);
    Moments m = { 0 };
    for (int32_t i = 0; i < SEED_SWEEP; i++) {
        moments_add(&m, (double)rng_range(&r, -3, 5));
    }
    CHECK(m.min >= -3 && m.max < 5, "rng_range(-3, 5) stays in [-3, 5)");
    CHECK(fabs(moments_mean(&m) - 1) < 0.03, "its mean is the midpoint, 1");
    CHECK(fabs(moments_variance(&m) - 64.0 / 12) < 0.1, "its variance is width^2 / 12");
    CHECK(rng_range(&r, 2.5f, 2.5f) == 2.5f, "an empty range returns its bound");
    return failures;
}

/* the largest rng_unit is UNIT_MAX, so the top of rng_range is lerpf(lo, hi, UNIT_MAX) */
static int32_t test_rng_range_rounding_at_the_top(void) {
    int32_t failures = 0;
    bool index_safe = true;
    for (int32_t n = 1; n <= 4096; n++) {
        index_safe = index_safe && lerpf(0, (float)n, UNIT_MAX) < (float)n;
    }
    for (float n = 8192; n < 16777216.0f; n *= 2) {
        index_safe = index_safe && lerpf(0, n, UNIT_MAX) < n && lerpf(0, n + 1, UNIT_MAX) < n + 1;
    }
    CHECK(index_safe, "rng_range(0, n) is always below n: safe as an index");
    CHECK(lerpf(1, 2, UNIT_MAX) == 2, "with lo != 0 the top can round up to hi (documented)");
    return failures;
}

/* seeded with `seed`, the state is not the fixed point 0 and the output keeps changing */
static bool generator_runs(uint32_t seed) {
    Rng r;
    rng_seed(&r, seed);
    uint32_t first = rng_u32(&r), second = rng_u32(&r), third = rng_u32(&r);
    return r.state != 0 && first != 0 && second != 0 && first != second && second != third;
}

static double stream_correlation(uint32_t seed_a, uint32_t seed_b) {
    Rng a, b;
    rng_seed(&a, seed_a);
    rng_seed(&b, seed_b);
    Correlation c = { 0 };
    for (int32_t i = 0; i < CORRELATION_DRAWS; i++) {
        correlation_add(&c, (double)rng_unit(&a), (double)rng_unit(&b));
    }
    return correlation_r(&c);
}
