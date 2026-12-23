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
#define SLOPE_SAMPLES 100000
#define SPREAD_CELLS 1000.0f /* scattered samples cover -1000..1000 cells on both axes */
#define SALT_POINTS 0x5A17u
/* Four independent corners, slopes uniform on |x| + |y| = 1 (each component has variance 1/3,
 * no covariance): 4/3 E[w^2 (dx^2 + dy^2)] = 8/3 E[(1 - fade)^2 t^2] E[(1 - fade)^2], the two
 * means over 0..1 being 535/18018 and 181/462 */
#define NOISE_VARIANCE (8.0 / 3 * 535 / 18018 * 181 / 462 * 0.93 * 0.93)
#define FBM4_VARIANCE (NOISE_VARIANCE * (1 + 0.25 + 0.0625 + 0.015625) / (1.875 * 1.875))
#define STEP_CELLS 1e-3f
#define CREASE_STEP (1.0f / 256)
#define ROW_MAX 67 /* 8 blocks of 8 and a tail of 3 */
#define ROW_CANARY -123.0f

typedef struct { /* how much the slope and the curvature differ between the two sides of a point */
    float slope_jump, curvature_jump;
} Crease;

typedef struct { /* the share of slopes within 11.25 degrees of an axis, and of a diagonal */
    double axis, diagonal;
} SlopeShares;

static float scattered(int32_t i, int32_t axis);
static float largest_step(Vec2 start, Vec2 step, int32_t steps);
static Crease crease_at(Vec2 at, Vec2 step);
static SlopeShares slope_shares(int32_t octaves, float distance);
static double field_correlation(Vec2 offset, uint32_t other_seed);
static bool same_bits(const float *a, const float *b, int32_t count);
static uint32_t hash_of_floats(const float *values, int32_t count);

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
    CHECK_NEAR(mid_slope, NOISE_MAX_SLOPE / NOISE_GAIN, 1e-3f);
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

/* the slope vector walks clockwise once around |x| + |y| = 1 */
TEST(corner_slope_walks_around_the_unit_square) {
    CHECK(noise_corner(0u, 1, 0) == 1 && noise_corner(0u, 0, 1) == 0); /* east */
    CHECK(noise_corner(0x40000000u, 1, 0) == 0 && noise_corner(0x40000000u, 0, 1) == -1);
    CHECK(noise_corner(0x80000000u, 1, 0) == -1 && noise_corner(0x80000000u, 0, 1) == 0);
    CHECK(noise_corner(0xC0000000u, 1, 0) == 0 && noise_corner(0xC0000000u, 0, 1) == 1);
    CHECK(noise_corner(0x20000000u, 1, 0) == 0.5f && noise_corner(0x20000000u, 0, 1) == -0.5f);
    CHECK(noise_corner(0u, 0.25f, 0.5f) == 0.25f); /* slope times offset */
    float worst = 0;
    for (int32_t i = 0; i < 100000; i++) {
        uint32_t bits = hash_u32((uint32_t)i);
        float size = fabsf(noise_corner(bits, 1, 0)) + fabsf(noise_corner(bits, 0, 1));
        worst = fmaxf(worst, fabsf(size - 1));
    }
    CHECK_NEAR(worst, 0, 1e-6f);
}

TEST(noise_is_one_half_at_lattice_points) {
    int32_t other = 0;
    for (int32_t iy = -20; iy <= 20; iy++) {
        for (int32_t ix = -20; ix <= 20; ix++) {
            other += noise2((float)ix, (float)iy, SEED) != 0.5f;
        }
    }
    CHECK_INT(other, 0);
}

TEST(noise_blends_corner_slopes_by_the_fade) {
    float worst_centre = 0, worst_edge = 0;
    for (int32_t i = 0; i < 1000; i++) {
        int32_t ix = (int32_t)scattered(i, 0), iy = (int32_t)scattered(i, 1);
        uint32_t sw = hash2_u32(ix, iy, SEED), se = hash2_u32(ix + 1, iy, SEED);
        uint32_t nw = hash2_u32(ix, iy + 1, SEED), ne = hash2_u32(ix + 1, iy + 1, SEED);
        /* at the cell centre: the mean of the four slopes, each half a cell away */
        float mean = (noise_corner(sw, 0.5f, 0.5f) + noise_corner(se, -0.5f, 0.5f) +
                      noise_corner(nw, 0.5f, -0.5f) + noise_corner(ne, -0.5f, -0.5f)) /
                     4;
        float centre = noise2((float)ix + 0.5f, (float)iy + 0.5f, SEED);
        worst_centre = fmaxf(worst_centre, fabsf(centre - (0.5f + NOISE_GAIN * mean)));
        /* along the south edge: only the two southern slopes, blended by fade(t) */
        float t = (float)(i % 31 + 1) / 32;
        float blend = lerpf(noise_corner(sw, t, 0), noise_corner(se, t - 1, 0), noise_fade(t));
        float edge = noise2((float)ix + t, (float)iy, SEED);
        worst_edge = fmaxf(worst_edge, fabsf(edge - (0.5f + NOISE_GAIN * blend)));
    }
    CHECK_NEAR(worst_centre, 0, 1e-6f);
    CHECK_NEAR(worst_edge, 0, 1e-6f);
}

/* The proof that no hash can push the noise out of 0..1. A slope on |x| + |y| = 1 times an
 * offset (dx, dy) is at most max(|dx|, |dy|), so the noise is at most NOISE_GAIN times the
 * fade-weighted mean of those four maxima away from 0.5. That bound is symmetric about the
 * cell centre on both axes and changes by at most 2 * 1.875 + 1 = 4.75 per cell on each, so
 * between the points of this grid it exceeds the largest one found by at most 4.75 steps. */
TEST(noise_cannot_leave_the_unit_interval) {
    const int32_t half_cell = 1024;
    const double step = 0.5 / half_cell, rounding = 1e-6;
    double largest = 0;
    for (int32_t j = 0; j <= half_cell; j++) {
        double y = j * step, north = (double)noise_fade((float)y), south = 1 - north;
        for (int32_t i = 0; i <= half_cell; i++) {
            double x = i * step, east = (double)noise_fade((float)x), west = 1 - east;
            double bound = west * south * fmax(x, y) + east * south * fmax(1 - x, y) +
                           west * north * fmax(x, 1 - y) + east * north * fmax(1 - x, 1 - y);
            largest = fmax(largest, bound);
        }
    }
    CHECK_NEAR(largest, 0.5353, 1e-4); /* the figure in noise.h */
    CHECK((double)NOISE_GAIN * (largest + 4.75 * step) + rounding < 0.5);
}

TEST(noise_stays_in_unit_interval) {
    bool inside = true;
    for (int32_t i = 0; i < 100000; i++) { /* a hair below a lattice line, where fade is nearly 1 */
        float line = floorf(scattered(i, 0)), x = nextafterf(line, -INFINITY);
        float v = noise2(x, scattered(i, 1), SEED), w = noise2(scattered(i, 1), x, SEED);
        inside = inside && v >= 0 && v <= 1 && w >= 0 && w <= 1;
    }
    CHECK(inside);
    /* at the coordinate limit every float is a lattice point */
    CHECK(noise2(NOISE_COORD_LIMIT, -NOISE_COORD_LIMIT, SEED) == 0.5f);
}

TEST(noise_mean_and_variance) {
    Moments m = { 0 };
    for (int32_t i = 0; i < SAMPLES; i++) {
        moments_add(&m, (double)noise2(scattered(i, 0), scattered(i, 1), SEED));
    }
    printf("  noise2: mean %.5f (0.5), variance %.5f (%.5f), range %.4f..%.4f over %d points\n",
           moments_mean(&m), moments_variance(&m), NOISE_VARIANCE, m.min, m.max, SAMPLES);
    CHECK_NEAR(moments_mean(&m), 0.5, 0.005);
    CHECK_REL(moments_variance(&m), NOISE_VARIANCE, 0.03);
    CHECK(m.min >= 0);
    CHECK(m.max <= 1);
    /* nearly the whole range is used */
    CHECK(m.min < 0.05);
    CHECK(m.max > 0.95);
}

TEST(noise_step_is_bounded_by_max_slope) {
    /* each walk crosses 40 cells, the origin and negative coordinates included */
    float along_x = largest_step((Vec2){ -20.0f, 0.37f }, (Vec2){ STEP_CELLS, 0 }, 40000);
    float along_y = largest_step((Vec2){ -0.81f, -20.0f }, (Vec2){ 0, STEP_CELLS }, 40000);
    float limit = NOISE_MAX_SLOPE * STEP_CELLS * 1.01f;
    printf("  noise2: largest change over %.0e cells is %.6f along x, %.6f along y (limit %.6f)\n",
           (double)STEP_CELLS, (double)along_x, (double)along_y, (double)limit);
    CHECK(along_x <= limit);
    CHECK(along_y <= limit);
    /* and the walks did meet a steep cell */
    CHECK(along_x > 0.5f * limit);
    CHECK(along_y > 0.5f * limit);
}

TEST(noise_has_no_crease_at_lattice_lines) {
    float worst_kink = 0, worst_bend = 0;
    for (int32_t i = 0; i < 1000; i++) {
        Vec2 east_line = { floorf(scattered(i, 0)), scattered(i, 1) };
        Vec2 north_line = { scattered(i, 1), floorf(scattered(i, 0)) };
        Crease across_x = crease_at(east_line, (Vec2){ CREASE_STEP, 0 });
        Crease across_y = crease_at(north_line, (Vec2){ 0, CREASE_STEP });
        worst_kink = fmaxf(worst_kink, fmaxf(across_x.slope_jump, across_y.slope_jump));
        worst_bend = fmaxf(worst_bend, fmaxf(across_x.curvature_jump, across_y.curvature_jump));
    }
    CHECK(worst_kink < 0.01f);
    CHECK(worst_bend < 2.0f); /* 10 with the cubic fade 3t^2 - 2t^3 */
}

/* Finite differences over `distance` cells at scattered points. With no preferred direction a
 * quarter of the slopes lie within 11.25 degrees of an axis and a quarter within 11.25 degrees
 * of a diagonal; noise that shows its grid does not (blended lattice values: 0.50 and 0.14). */
TEST(slopes_point_in_every_direction_equally_often) {
    const struct {
        int32_t octaves;
        float distance;
    } fields[] = { { 1, 0.02f }, { 1, 0.4f }, { 4, 0.4f }, { 6, 0.4f } };
    for (int32_t f = 0; f < 4; f++) {
        SlopeShares shares = slope_shares(fields[f].octaves, fields[f].distance);
        printf("  slopes of %d octave(s) over %.2f cells: %.3f near an axis, %.3f near a diagonal "
               "(0.25)\n",
               fields[f].octaves, (double)fields[f].distance, shares.axis, shares.diagonal);
        CHECK_NEAR(shares.axis, 0.25, 0.015);
        CHECK_NEAR(shares.diagonal, 0.25, 0.015);
    }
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
        float second = noise2(2 * x + FBM_OCTAVE_SHIFT_X, 2 * y + FBM_OCTAVE_SHIFT_Y,
                              SEED + FBM_OCTAVE_SEED_STEP);
        float third = noise2(4 * x + 2 * FBM_OCTAVE_SHIFT_X, 4 * y + 2 * FBM_OCTAVE_SHIFT_Y,
                             SEED + 2 * FBM_OCTAVE_SEED_STEP);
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
    /* the variance of four independent octaves */
    CHECK_REL(moments_variance(&m), FBM4_VARIANCE, 0.04);
}

/* noise2 is 0.5 at every lattice point and varies little along a lattice line. Were the
 * octaves not moved on both axes, those lines would coincide and show in the sum. */
TEST(fbm_varies_on_base_lattice_lines_as_elsewhere) {
    Moments on_x_line = { 0 }, on_y_line = { 0 };
    for (int32_t i = 0; i < FBM_SAMPLES; i++) {
        float x = scattered(i, 0), y = scattered(i, 1);
        moments_add(&on_x_line, (double)fbm2(floorf(x), y, SEED, 4));
        moments_add(&on_y_line, (double)fbm2(x, floorf(y), SEED, 4));
    }
    /* measured 0.78 and 0.74 of the whole field's variance; 0.64 with a shift left out */
    CHECK(moments_variance(&on_x_line) > 0.70 * FBM4_VARIANCE);
    CHECK(moments_variance(&on_y_line) > 0.70 * FBM4_VARIANCE);
}

/* around the world origin every octave samples near its own origin, so octaves that shared a
 * seed between two fields would show here first */
TEST(fbm_fields_of_nearby_seeds_are_unrelated_near_the_origin) {
    for (uint32_t seed_step = 1; seed_step <= 3; seed_step++) {
        Correlation c = { 0 };
        for (uint32_t seed = 0; seed < 50000; seed++) {
            correlation_add(&c, (double)fbm2(-0.618f, -0.755f, seed, 4),
                            (double)fbm2(-0.618f, -0.755f, seed + seed_step, 4));
        }
        CHECK_NEAR(correlation_r(&c), 0, 0.02);
    }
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

/* the shape of every generated world: it may change only on purpose */
TEST(recorded_noise_has_not_changed) {
    float row[ROW_MAX];
    noise2_row(row, ROW_MAX, (NoiseRow){ -3.7f, 0.31f, 0.11f, SEED });
    CHECK_GOLDEN("noise2_row", hash_of_floats(row, ROW_MAX));
    float height = fbm2(1.37f, -0.81f, SEED, 6);
    CHECK_GOLDEN("fbm2_6_octaves", hash_of_floats(&height, 1));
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

/* one-sided differences on both sides of `at`, along `step` */
static Crease crease_at(Vec2 at, Vec2 step) {
    float n[5], h = step.x + step.y;
    for (int32_t k = 0; k < 5; k++) {
        n[k] = noise2(at.x + (float)(k - 2) * step.x, at.y + (float)(k - 2) * step.y, SEED);
    }
    float slope_before = (n[2] - n[1]) / h, slope_after = (n[3] - n[2]) / h;
    float curvature_before = (n[0] - 2 * n[1] + n[2]) / (h * h);
    float curvature_after = (n[2] - 2 * n[3] + n[4]) / (h * h);
    return (Crease){ fabsf(slope_after - slope_before), fabsf(curvature_after - curvature_before) };
}

static SlopeShares slope_shares(int32_t octaves, float distance) {
    const float tan_11_25 = 0.19891237f, tan_33_75 = 0.66817864f;
    float half = distance / 2;
    int32_t near_axis = 0, near_diagonal = 0;
    for (int32_t i = 0; i < SLOPE_SAMPLES; i++) {
        float x = scattered(i, 0), y = scattered(i, 1);
        float along_x = fabsf(fbm2(x + half, y, SEED, octaves) - fbm2(x - half, y, SEED, octaves));
        float along_y = fabsf(fbm2(x, y + half, SEED, octaves) - fbm2(x, y - half, SEED, octaves));
        float smaller = fminf(along_x, along_y), larger = fmaxf(along_x, along_y);
        near_axis += smaller < tan_11_25 * larger;
        near_diagonal += smaller > tan_33_75 * larger;
    }
    return (SlopeShares){ (double)near_axis / SLOPE_SAMPLES,
                          (double)near_diagonal / SLOPE_SAMPLES };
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

/* FNV-1a over the raw bits, a word at a time */
static uint32_t hash_of_floats(const float *values, int32_t count) {
    uint32_t hash = 2166136261u;
    for (int32_t i = 0; i < count; i++) {
        uint32_t bits;
        memcpy(&bits, &values[i], sizeof bits);
        hash = (hash ^ bits) * 16777619u;
    }
    return hash;
}
