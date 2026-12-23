#include <float.h>
#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "check.h"
#include "noise.h"
#include "stats.h"

#define SEED 7u
#define SAMPLES 1000000
#define FBM_SAMPLES 200000
#define SPREAD_CELLS 1000.0f /* scattered samples cover -1000..1000 cells on both axes */
#define SALT_POINTS 0x5A17u
/* E[fade^2 + (1 - fade)^2] over a cell is 181/231; a bilinear blend of four
 * independent uniforms (variance 1/12) therefore has variance (181/231)^2 / 12 */
#define NOISE_VARIANCE 0.051163
#define FBM4_VARIANCE (NOISE_VARIANCE * (1 + 0.25 + 0.0625 + 0.015625) / (1.875 * 1.875))
#define STEP_CELLS 1e-3f
#define ROW_MAX 67 /* 8 blocks of 8 and a tail of 3 */
#define ROW_CANARY -123.0f

static float scattered(int32_t i, int32_t axis);
static float largest_step(Vec2 start, Vec2 step, int32_t steps);
static double field_correlation(Vec2 offset, uint32_t other_seed);
static bool same_bits(const float *a, const float *b, int32_t count);

TEST(noise_fade_ends_midpoint_and_symmetry) {
    /* fade(0) = 0 and fade(1) = 1 exactly */
    CHECK(noise_fade(0) == 0);
    CHECK(noise_fade(1) == 1);
    /* fade(1/2) = 1/2 exactly */
    CHECK(noise_fade(0.5f) == 0.5f);
    /* fade(1/4) = 53/512 */
    CHECK_NEAR(noise_fade(0.25f), 53.0f / 512, 1e-7f);
    bool symmetric = true, rising = true;
    for (int32_t i = 0; i <= 64; i++) {
        float t = (float)i / 64;
        symmetric = symmetric && fabsf(noise_fade(t) + noise_fade(1 - t) - 1) < 1e-6f;
        rising = rising && (i == 0 || noise_fade(t) > noise_fade((float)(i - 1) / 64));
    }
    CHECK(symmetric);
    CHECK(rising);
    float h = 1.0f / 1024;
    float mid_slope = (noise_fade(0.5f + h) - noise_fade(0.5f - h)) / (2 * h);
    /* the steepest slope, at 1/2, is 1.875 */
    CHECK_NEAR(mid_slope, NOISE_MAX_SLOPE, 1e-3f);
}

/* fade(t) = 10 t^3 (1 - 1.5 t + 0.6 t^2): it leaves 0 as a pure cubic, and by
 * the mirror symmetry arrives at 1 the same way. Value, slope and curvature all
 * meet the flat neighbour, which is what leaves no crease for slope shading. */
TEST(noise_fade_is_flat_at_both_ends) {
    bool cubic_at_zero = true, cubic_at_one = true;
    for (int32_t k = 3; k <= 10; k++) {
        float t = ldexpf(1.0f, -k), cube = 10 * t * t * t, from_zero = noise_fade(t);
        cubic_at_zero = cubic_at_zero && from_zero <= cube * (1 + FLT_EPSILON) &&
                        from_zero >= cube * (1 - 1.5f * t);
    }
    for (int32_t k = 3; k <= 6; k++) { /* nearer to 1 than 2^-6 a float cannot resolve t^3 */
        float t = ldexpf(1.0f, -k), cube = 10 * t * t * t, to_one = 1 - noise_fade(1 - t);
        cubic_at_one = cubic_at_one && to_one <= cube + 2 * FLT_EPSILON &&
                       to_one >= cube * (1 - 1.5f * t) - 2 * FLT_EPSILON;
    }
    /* fade leaves 0 as 10 t^3: no slope, no curvature */
    CHECK(cubic_at_zero);
    /* fade arrives at 1 as 1 - 10 (1 - t)^3 */
    CHECK(cubic_at_one);
}

TEST(noise_fade_stays_in_unit_interval) {
    bool inside = true;
    for (int32_t i = 0; i <= 65536; i++) {
        float s = noise_fade((float)i / 65536);
        inside = inside && s >= 0 && s <= 1;
    }
    float t = 1.0f;
    for (int32_t i = 0; i < 100000; i++) { /* the floats just below 1, where Horner overshoots */
        t = nextafterf(t, 0);
        inside = inside && noise_fade(t) <= 1 && noise_fade(1 - t) >= 0;
    }
    CHECK(inside);
}

TEST(noise_next_cell_wraps) {
    CHECK(noise_next_cell(-1) == 0);
    CHECK(noise_next_cell(41) == 42);
    CHECK(noise_next_cell(INT32_MAX) == INT32_MIN);
}

TEST(noise_equals_lattice_values_at_lattice_points) {
    bool exact = true;
    for (int32_t iy = -20; iy <= 20; iy++) {
        for (int32_t ix = -20; ix <= 20; ix++) {
            exact = exact && noise2((float)ix, (float)iy, SEED) == hash_unit(ix, iy, SEED);
        }
    }
    /* at a lattice point the noise is that point's hash_unit, negatives included */
    CHECK(exact);
}

TEST(noise_blends_corners_by_the_fade) {
    bool centre_is_mean = true, edge_is_fade_blend = true;
    for (int32_t i = 0; i < 1000; i++) {
        int32_t ix = (int32_t)scattered(i, 0), iy = (int32_t)scattered(i, 1);
        float sw = hash_unit(ix, iy, SEED), se = hash_unit(ix + 1, iy, SEED);
        float nw = hash_unit(ix, iy + 1, SEED), ne = hash_unit(ix + 1, iy + 1, SEED);
        float centre = noise2((float)ix + 0.5f, (float)iy + 0.5f, SEED);
        centre_is_mean = centre_is_mean && fabsf(centre - (sw + se + nw + ne) / 4) < 1e-6f;
        float t = (float)(i % 31 + 1) / 32;
        float on_south_edge = noise2((float)ix + t, (float)iy, SEED);
        edge_is_fade_blend = edge_is_fade_blend && on_south_edge == lerpf(sw, se, noise_fade(t));
    }
    /* the cell centre is the mean of the four corners */
    CHECK(centre_is_mean);
    /* along a lattice line it is lerp(corner, corner, fade(t)) exactly */
    CHECK(edge_is_fade_blend);
}

TEST(noise_stays_in_unit_interval) {
    bool inside = true;
    for (int32_t i = 0; i < 100000; i++) { /* a hair below a lattice line, where fade is nearly 1 */
        float line = floorf(scattered(i, 0)), x = nextafterf(line, -INFINITY);
        float v = noise2(x, scattered(i, 1), SEED), w = noise2(scattered(i, 1), x, SEED);
        inside = inside && v >= 0 && v <= 1 && w >= 0 && w <= 1;
    }
    float at_limit = noise2(NOISE_COORD_LIMIT, -NOISE_COORD_LIMIT, SEED);
    /* noise2 stays in [0, 1] next to 100000 lattice lines, on both axes */
    CHECK(inside);
    /* noise2 is still a noise value at the coordinate limit */
    CHECK(at_limit >= 0);
    CHECK(at_limit <= 1);
}

TEST(noise_mean_and_variance) {
    Moments m = { 0 };
    for (int32_t i = 0; i < SAMPLES; i++) {
        moments_add(&m, (double)noise2(scattered(i, 0), scattered(i, 1), SEED));
    }
    printf("  noise2: mean %.5f (0.5), variance %.5f (%.5f), range %.4f..%.4f over %d points\n",
           moments_mean(&m), moments_variance(&m), NOISE_VARIANCE, m.min, m.max, SAMPLES);
    CHECK_NEAR(moments_mean(&m), 0.5, 0.005);
    /* noise2 variance is (181/231)^2 / 12 = 0.0512 +/- 3 % */
    CHECK_NEAR(moments_variance(&m) / NOISE_VARIANCE, 1, 0.03);
    /* noise2 stays in [0, 1] at a million scattered points */
    CHECK(m.min >= 0);
    CHECK(m.max <= 1);
    /* noise2 uses its whole range */
    CHECK(m.min < 0.02);
    CHECK(m.max > 0.98);
}

TEST(noise_step_is_bounded_by_max_slope) {
    /* each walk crosses 12 cells, the origin and negative coordinates included */
    float along_x = largest_step((Vec2){ -6.0f, 0.37f }, (Vec2){ STEP_CELLS, 0 }, 12000);
    float along_y = largest_step((Vec2){ -0.81f, -6.0f }, (Vec2){ 0, STEP_CELLS }, 12000);
    float limit = NOISE_MAX_SLOPE * STEP_CELLS * 1.01f;
    printf("  noise2: largest change over %.0e cells is %.6f along x, %.6f along y (limit %.6f)\n",
           (double)STEP_CELLS, (double)along_x, (double)along_y, (double)limit);
    /* a step of 1e-3 cells changes noise2 by <= 1.875e-3 */
    CHECK(along_x <= limit);
    CHECK(along_y <= limit);
    /* and the walks did meet a steep cell */
    CHECK(along_x > 0.5f * limit);
    CHECK(along_y > 0.5f * limit);
}

TEST(noise_has_no_crease_at_lattice_lines) {
    float offset = 1.0f / 256, worst_jump = 0, worst_slope = 0;
    for (int32_t i = 0; i < 1000; i++) {
        float line = floorf(scattered(i, 0)), across = scattered(i, 1);
        float before = noise2(line - offset, across, SEED), at = noise2(line, across, SEED);
        float after = noise2(line + offset, across, SEED);
        worst_jump = fmaxf(worst_jump, fmaxf(fabsf(at - before), fabsf(after - at)));
        worst_slope = fmaxf(worst_slope, fabsf(after - before) / (2 * offset));
        before = noise2(across, line - offset, SEED);
        after = noise2(across, line + offset, SEED);
        worst_slope = fmaxf(worst_slope, fabsf(after - before) / (2 * offset));
    }
    /* fade(1/256) = 5.9e-7, so both sides sit within that of the line's own value */
    /* the value is continuous across a lattice line */
    CHECK(worst_jump < 1e-6f);
    /* the slope across a lattice line is zero from both sides */
    CHECK(worst_slope < 2e-4f);
}

TEST(noise_seeds_and_distant_places_are_unrelated) {
    CHECK_NEAR(field_correlation((Vec2){ 0, 0 }, SEED), 1, 1e-9);
    /* seed + 1 is another field */
    CHECK_NEAR(field_correlation((Vec2){ 0, 0 }, SEED + 1), 0, 0.02);
    const float shifts[] = { 2, 3, 16, 64, 500, 4096 };
    double worst = 0;
    for (int32_t i = 0; i < 6; i++) {
        worst = fmax(worst, fabs(field_correlation((Vec2){ shifts[i], 0 }, SEED)));
        worst = fmax(worst, fabs(field_correlation((Vec2){ 0, shifts[i] }, SEED)));
    }
    /* the field does not repeat 2 to 4096 cells away on either axis */
    CHECK(worst < 0.02);
}

/* out of range, the float -> int conversion yields INT32_MIN on x86-64 and the
 * position inside that "cell" is astronomically large: the result is infinite
 * or NaN, never a believable value. volatile keeps this at run time. */
TEST(noise_nan_gives_nan_and_far_out_is_not_finite) {
    volatile float nan = NAN, inf = INFINITY, far = 3e9f;
    CHECK(isnan(noise2(nan, 0.5f, SEED)));
    CHECK(isnan(noise2(0.5f, nan, SEED)));
    CHECK(isnan(fbm2(nan, 0.5f, SEED, 4)));
    /* an infinite coordinate gives a result that is not finite */
    CHECK(!isfinite(noise2(inf, 0.5f, SEED)));
    CHECK(!isfinite(noise2(0.5f, -inf, SEED)));
    /* a coordinate beyond 2^31 gives a result that is not finite */
    CHECK(!isfinite(noise2(far, 0.5f, SEED)));
    CHECK(!isfinite(noise2(-far, 0.5f, SEED)));
}

TEST(fbm_one_octave_is_noise) {
    bool same = true, floor_is_one = true;
    for (int32_t i = 0; i < 1000; i++) {
        float x = scattered(i, 0), y = scattered(i, 1), n = noise2(x, y, SEED);
        same = same && fbm2(x, y, SEED, 1) == n;
        floor_is_one = floor_is_one && fbm2(x, y, SEED, 0) == n && fbm2(x, y, SEED, -3) == n;
    }
    CHECK(same);
    CHECK(floor_is_one);
}

TEST(fbm_is_the_documented_octave_sum) {
    bool matches = true;
    for (int32_t i = 0; i < 1000; i++) {
        float x = scattered(i, 0) / 8, y = scattered(i, 1) / 8;
        float base = noise2(x, y, SEED);
        float second = noise2(2 * x + FBM_OCTAVE_SHIFT_X, 2 * y + FBM_OCTAVE_SHIFT_Y, SEED + 1);
        float third =
            noise2(4 * x + 2 * FBM_OCTAVE_SHIFT_X, 4 * y + 2 * FBM_OCTAVE_SHIFT_Y, SEED + 2);
        float expected = (base + 0.5f * second + 0.25f * third) / 1.75f;
        matches = matches && fabsf(fbm2(x, y, SEED, 3) - expected) < 1e-6f;
    }
    /* 3 octaves: (n0 + n1 / 2 + n2 / 4) / 1.75 at frequencies 1, 2, 4 */
    CHECK(matches);
}

TEST(fbm_mean_variance_and_range) {
    Moments m = { 0 };
    for (int32_t i = 0; i < FBM_SAMPLES; i++) {
        moments_add(&m, (double)fbm2(scattered(i, 0), scattered(i, 1), SEED, 4));
    }
    printf("  fbm2 x4: mean %.5f (0.5), variance %.5f (%.5f), range %.4f..%.4f over %d points\n",
           moments_mean(&m), moments_variance(&m), FBM4_VARIANCE, m.min, m.max, FBM_SAMPLES);
    CHECK(m.min >= 0);
    CHECK(m.max <= 1);
    CHECK_NEAR(moments_mean(&m), 0.5, 0.005);
    /* fbm2 variance is that of four independent octaves, 0.0193 +/- 4 % */
    CHECK_NEAR(moments_variance(&m) / FBM4_VARIANCE, 1, 0.04);
}

TEST(fbm_slope_does_not_vanish_on_base_lattice_lines) {
    float offset = 1.0f / 256;
    double noise_slope = 0, fbm_slope = 0;
    for (int32_t i = 0; i < 1000; i++) {
        float line = floorf(scattered(i, 0)), y = scattered(i, 1);
        noise_slope +=
            fabs((double)(noise2(line + offset, y, SEED) - noise2(line - offset, y, SEED)));
        fbm_slope +=
            fabs((double)(fbm2(line + offset, y, SEED, 4) - fbm2(line - offset, y, SEED, 4)));
    }
    noise_slope /= 1000 * 2 * (double)offset;
    fbm_slope /= 1000 * 2 * (double)offset;
    /* one octave is flat across its own lattice lines */
    CHECK(noise_slope < 2e-4);
    /* four shifted octaves are not: no line of zero slope in the sum */
    CHECK(fbm_slope > 0.1);
}

TEST(noise_rows_match_scalar_bit_for_bit) {
    const int32_t counts[] = { 0, 1, 7, 8, 9, 64, ROW_MAX };
    const NoiseRow rows[] = { { -3.7f, 0.31f, 0.11f, SEED },
                              { 900.25f, -41.5f, -0.4f, SEED + 9 },
                              { 0.0f, 0.0f, 1.0f, 1u },
                              { 5.5f, 2.5f, 0.0f, 3u } };
    bool same = true, canary_kept = true;
    for (int32_t r = 0; r < 4; r++) {
        for (int32_t c = 0; c < 7; c++) {
            float row_out[ROW_MAX + 1], scalar_out[ROW_MAX + 1];
            row_out[counts[c]] = ROW_CANARY;
            noise2_row(row_out, counts[c], rows[r]);
            for (int32_t i = 0; i < counts[c]; i++) {
                scalar_out[i] = noise2(rows[r].x0 + (float)i * rows[r].dx, rows[r].y, rows[r].seed);
            }
            same = same && same_bits(row_out, scalar_out, counts[c]);
            canary_kept = canary_kept && row_out[counts[c]] == ROW_CANARY;
        }
    }
    /* noise2_row equals noise2 bit for bit for 0 to 67 samples, both directions */
    CHECK(same);
    /* noise2_row writes exactly `count` floats */
    CHECK(canary_kept);
    float untouched = ROW_CANARY;
    noise2_row(&untouched, -5, rows[0]);
    CHECK(untouched == ROW_CANARY);
}

/* (1 + 2^-23)^2 - (1 + 2^-22) is 0 when the product is rounded before the
 * subtraction and 2^-46 when the two are fused into one FMA. The noise's "same
 * bits everywhere" promise, and noise_fade staying inside 0..1, need the
 * former: this fails if a flag such as -ffp-contract=fast is ever added. */
TEST(build_does_not_fuse_multiply_add) {
    volatile float factor = 1.0f + ldexpf(1.0f, -23), rounded_square = 1.0f + ldexpf(1.0f, -22);
    float a = factor, b = factor, c = rounded_square;
    /* a * b - c rounds the product first (no FMA contraction) */
    CHECK(a * b - c == 0);
}

/* sample i's coordinate on one axis: -SPREAD_CELLS..SPREAD_CELLS, never on a lattice line twice */
static float scattered(int32_t i, int32_t axis) {
    return (2 * hash_unit(i, axis, SALT_POINTS) - 1) * SPREAD_CELLS;
}

static float largest_step(Vec2 start, Vec2 step, int32_t steps) {
    float largest = 0, previous = noise2(start.x, start.y, SEED);
    for (int32_t i = 1; i <= steps; i++) {
        float here = noise2(start.x + (float)i * step.x, start.y + (float)i * step.y, SEED);
        largest = fmaxf(largest, fabsf(here - previous));
        previous = here;
    }
    return largest;
}

/* correlation of the SEED field with the `other_seed` field `offset` cells away */
static double field_correlation(Vec2 offset, uint32_t other_seed) {
    Correlation c = { 0 };
    for (int32_t i = 0; i < 100000; i++) {
        float x = scattered(i, 0), y = scattered(i, 1);
        correlation_add(&c, (double)noise2(x, y, SEED),
                        (double)noise2(x + offset.x, y + offset.y, other_seed));
    }
    return correlation_r(&c);
}

static bool same_bits(const float *a, const float *b, int32_t count) {
    return count <= 0 || memcmp(a, b, (size_t)count * sizeof *a) == 0;
}
