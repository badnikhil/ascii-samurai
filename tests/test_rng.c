#include <math.h>
#include <stdbool.h>
#include <stdio.h>

#include "check.h"
#include "rng.h"
#include "stats.h"

#define DRAWS 1000000
#define SEQUENCE_DRAWS 1000
#define SEED_SWEEP 100000
#define CORRELATION_DRAWS 200000
#define DEAD_SEED_OF_OLD_SEEDING 4050964655u /* seed * 2654435761 + 1 == 0 */
#define WORLD_SEED 7u

static bool generator_runs(uint32_t seed);
static double stream_correlation(uint32_t seed_a, uint32_t seed_b);

TEST(same_seed_gives_the_same_sequence) {
    Rng first, second;
    rng_seed(&first, 7);
    rng_seed(&second, 7);
    int32_t differing = 0;
    for (int32_t i = 0; i < SEQUENCE_DRAWS; i++) {
        differing += rng_u32(&first) != rng_u32(&second);
    }
    CHECK_INT(differing, 0);
}

TEST(different_seeds_give_different_sequences) {
    Rng first, second;
    rng_seed(&first, 7);
    rng_seed(&second, 8);
    int32_t equal = 0;
    for (int32_t i = 0; i < SEQUENCE_DRAWS; i++) {
        equal += rng_u32(&first) == rng_u32(&second);
    }
    CHECK_INT(equal, 0);
}

TEST(unit_stays_in_zero_to_one) {
    Rng rng;
    rng_seed(&rng, 3);
    int32_t out_of_range = 0;
    for (int32_t i = 0; i < SEQUENCE_DRAWS; i++) {
        float unit = rng_unit(&rng);
        out_of_range += !(unit >= 0.0f && unit < 1.0f);
    }
    CHECK_INT(out_of_range, 0);
}

TEST(rng_seed_never_gives_a_dead_generator) {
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
    /* seeds 0, 4050964655, their neighbours and the extremes all run */
    CHECK(problem_seeds_run);
    /* 100000 seeds from 0, around 4050964655, and as stream seeds all run */
    CHECK(sweep_runs);
}

TEST(rng_stream_seeds_are_nonzero_and_distinct) {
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
    /* no stream seed is zero for 100000 world seeds */
    CHECK(nonzero);
    /* the streams of one world seed all have different seeds */
    CHECK(distinct);
    /* another world seed gives another stream seed */
    CHECK(rng_stream_seed(WORLD_SEED, RNG_STREAM_WIND) != rng_stream_seed(8u, RNG_STREAM_WIND));
    /* only zero is replaced */
    CHECK(rng_nonzero(0) == RNG_NONZERO_STATE);
    CHECK(rng_nonzero(5) == 5);
}

/* a stream keeps its seed and its numbers for ever: old worlds are rebuilt from them */
TEST(recorded_streams_have_not_changed) {
    const struct {
        RngStream stream;
        const char *seed_key, *first_draw_key, *second_draw_key;
    } streams[] = {
        { RNG_STREAM_WORLD, "world_seed", "world_draw_1", "world_draw_2" },
        { RNG_STREAM_TERRAIN, "terrain_seed", "terrain_draw_1", "terrain_draw_2" },
        { RNG_STREAM_WIND, "wind_seed", "wind_draw_1", "wind_draw_2" },
        { RNG_STREAM_BODIES, "bodies_seed", "bodies_draw_1", "bodies_draw_2" },
        { RNG_STREAM_GRASS, "grass_seed", "grass_draw_1", "grass_draw_2" },
        { RNG_STREAM_HERO, "hero_seed", "hero_draw_1", "hero_draw_2" },
        { RNG_STREAM_STARS, "stars_seed", "stars_draw_1", "stars_draw_2" },
        { RNG_STREAM_ATMOSPHERE, "atmosphere_seed", "atmosphere_draw_1", "atmosphere_draw_2" },
        { RNG_STREAM_RAIN, "rain_seed", "rain_draw_1", "rain_draw_2" },
        { RNG_STREAM_PUDDLES, "puddles_seed", "puddles_draw_1", "puddles_draw_2" },
        { RNG_STREAM_KOI, "koi_seed", "koi_draw_1", "koi_draw_2" },
        { RNG_STREAM_FIREFLIES, "fireflies_seed", "fireflies_draw_1", "fireflies_draw_2" },
        { RNG_STREAM_BAMBOO, "bamboo_seed", "bamboo_draw_1", "bamboo_draw_2" },
        { RNG_STREAM_LAMPS, "lamps_seed", "lamps_draw_1", "lamps_draw_2" },
        { RNG_STREAM_TREES, "trees_seed", "trees_draw_1", "trees_draw_2" },
        { RNG_STREAM_DEER, "deer_seed", "deer_draw_1", "deer_draw_2" },
        { RNG_STREAM_VILLAGERS, "villagers_seed", "villagers_draw_1", "villagers_draw_2" },
        { RNG_STREAM_STORM, "storm_seed", "storm_draw_1", "storm_draw_2" },
    };
    const int32_t count = sizeof streams / sizeof streams[0];
    CHECK_INT(count, RNG_STREAM_COUNT); /* a new stream needs its row here */
    for (int32_t i = 0; i < count; i++) {
        uint32_t seed = rng_stream_seed(WORLD_SEED, streams[i].stream);
        Rng rng;
        rng_seed(&rng, seed);
        CHECK_GOLDEN(streams[i].seed_key, seed);
        CHECK_GOLDEN(streams[i].first_draw_key, rng_u32(&rng));
        CHECK_GOLDEN(streams[i].second_draw_key, rng_u32(&rng));
    }
}

TEST(rng_streams_are_uncorrelated) {
    double worst = 0;
    for (int32_t a = 0; a < RNG_STREAM_COUNT; a++) {
        for (int32_t b = a + 1; b < RNG_STREAM_COUNT; b++) {
            double r = stream_correlation(rng_stream_seed(WORLD_SEED, (RngStream)a),
                                          rng_stream_seed(WORLD_SEED, (RngStream)b));
            worst = fabs(r) > worst ? fabs(r) : worst;
        }
    }
    /* every pair of streams of one world seed has |r| < 0.01 */
    CHECK(worst < 0.01);
    double across_worlds = stream_correlation(rng_stream_seed(WORLD_SEED, RNG_STREAM_GRASS),
                                              rng_stream_seed(WORLD_SEED + 1, RNG_STREAM_GRASS));
    /* one stream under two world seeds has |r| < 0.01 */
    CHECK_NEAR(across_worlds, 0, 0.01);
    /* plain seeds 1 and 2 have |r| < 0.01 */
    CHECK_NEAR(stream_correlation(1u, 2u), 0, 0.01);
}

TEST(rng_unit_mean_and_variance) {
    Rng r;
    rng_seed(&r, rng_stream_seed(WORLD_SEED, RNG_STREAM_WORLD));
    Moments m = { 0 };
    for (int32_t i = 0; i < DRAWS; i++) {
        moments_add(&m, (double)rng_unit(&r));
    }
    printf("  rng_unit: mean %.5f (0.5), variance %.5f (%.5f) over %d draws\n", moments_mean(&m),
           moments_variance(&m), 1.0 / 12, DRAWS);
    /* rng_unit mean is 0.5 +/- 0.005 */
    CHECK_NEAR(moments_mean(&m), 0.5, 0.005);
    /* rng_unit variance is 1/12 +/- 2 % */
    CHECK_NEAR(moments_variance(&m) * 12, 1, 0.02);
    /* rng_unit stays in [0, 1) */
    CHECK(m.min >= 0);
    CHECK(m.max <= (double)UNIT_MAX);
    /* rng_unit reaches both ends of its range */
    CHECK(m.min < 1e-4);
    CHECK(m.max > 1 - 1e-4);
}

TEST(rng_range_stays_inside) {
    Rng r;
    rng_seed(&r, 11);
    Moments m = { 0 };
    for (int32_t i = 0; i < SEED_SWEEP; i++) {
        moments_add(&m, (double)rng_range(&r, -3, 5));
    }
    CHECK(m.min >= -3);
    CHECK(m.max < 5);
    /* its mean is the midpoint, 1 */
    CHECK_NEAR(moments_mean(&m), 1, 0.03);
    /* its variance is width^2 / 12 */
    CHECK_NEAR(moments_variance(&m), 64.0 / 12, 0.1);
    /* an empty range returns its bound */
    CHECK(rng_range(&r, 2.5f, 2.5f) == 2.5f);
}

/* the largest rng_unit is UNIT_MAX, so the top of rng_range is lerpf(lo, hi, UNIT_MAX) */
TEST(rng_range_rounding_at_the_top) {
    bool index_safe = true;
    for (int32_t n = 1; n <= 4096; n++) {
        index_safe = index_safe && lerpf(0, (float)n, UNIT_MAX) < (float)n;
    }
    for (float n = 8192; n < 16777216.0f; n *= 2) {
        index_safe = index_safe && lerpf(0, n, UNIT_MAX) < n && lerpf(0, n + 1, UNIT_MAX) < n + 1;
    }
    /* rng_range(0, n) is always below n: safe as an index */
    CHECK(index_safe);
    /* with lo != 0 the top can round up to hi (documented) */
    CHECK(lerpf(1, 2, UNIT_MAX) == 2);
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
