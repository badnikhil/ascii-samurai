/* noise: gradient noise on the integer lattice and its fractal sum, in 0..1.
 * Coordinates are in lattice cells: divide metres by the feature size first.
 * The scalar forms are inline because many systems sample them per cell; a
 * whole row of a grid goes through noise2_row, which gives the same bits for an
 * eighth of the time. Only + - * / and integer maths: the same result on
 * every machine, at every optimisation level and vector width, as long as the
 * build never fuses a multiply with an add (-std=c99 keeps -ffp-contract=off)
 * and never uses -ffast-math. */
#ifndef NOISE_H
#define NOISE_H
#include <stdint.h>

#include "hash.h"
#include "vec.h"

/* 2^24: from here on a float has no fraction left and the noise is 0.5
 * everywhere. Keep far below it: the fraction of a coordinate x is only as fine
 * as x * 2^-24. */
#define NOISE_COORD_LIMIT 16777216.0f
/* stretches the blended corner slopes, at most 0.5353 in size, to just under
 * the half width of 0..1; the largest value this can give is 0.9978 */
#define NOISE_GAIN 0.93f
#define NOISE_MAX_SLOPE (1.875f * NOISE_GAIN) /* largest change per cell along an axis */
#define FBM_LACUNARITY 2.0f
#define FBM_GAIN 0.5f
/* far apart, so that fields with nearby seeds share no octave */
#define FBM_OCTAVE_SEED_STEP 0x9E3779B9u
/* each octave's lattice is moved by a different fraction of a cell. Gradient
 * noise is 0.5 at its own lattice points; unmoved, every octave would be 0.5 at
 * the base octave's points and the sum would show that grid. */
#define FBM_OCTAVE_SHIFT_X 0.6180340f
#define FBM_OCTAVE_SHIFT_Y 0.7548777f

/* PERF: as a plain `static inline`, gcc -O2 leaves noise2 out of line inside
 * noise2_row: a call per sample, nothing hoisted, nothing vectorised. Forced
 * in: noise2_row 17.4 -> 1.8 ns a sample (make bench, 2026-12-23). */
#define NOISE_INLINE static inline __attribute__((always_inline))

typedef struct {
    float x0, y, dx; /* sample i is at (x0 + (float)i * dx, y) */
    uint32_t seed;
} NoiseRow;

/* out[i] == noise2 at sample i, bit for bit; `out` holds `count` floats */
void noise2_row(float *restrict out, int32_t count, NoiseRow row);

/* 6t^5 - 15t^4 + 10t^3: first and second derivative are zero at 0 and 1, so the
 * noise has no crease in value, slope or curvature at a lattice line. Written
 * as t^3 (1 + u (3 + 6u)), u = 1 - t, because this form stays inside 0..1 for
 * every float t in 0..1 (all 2^30 of them checked); the textbook Horner form
 * reaches 1.0000011 and would let the noise leave 0..1. */
static inline float noise_fade(float t) {
    float u = 1.0f - t, t_cubed = t * t * t;
    return t_cubed + t_cubed * (u * (3.0f + 6.0f * u));
}

static inline int32_t noise_next_cell(int32_t cell) {
    return (int32_t)((uint32_t)cell + 1u);
}

/* the slope one lattice point contributes, times the offset (dx, dy) from it.
 * `bits` walk the slope vector once around the square |x| + |y| = 1: it favours
 * the axes a little, which cancels the lattice's own lean to the diagonals, so
 * the finished field climbs equally often in every direction (within 11 degrees
 * of an axis: 25 % of one octave; 23 % with unit vectors, which need a sine). */
NOISE_INLINE float noise_corner(uint32_t bits, float dx, float dy) {
    const uint32_t quarter_turn = 0x40000000u;
    const float per_quarter = 1.0f / (float)quarter_turn;
    float slope_x = 1.0f - fabsf((float)(int32_t)bits * per_quarter);
    float slope_y = 1.0f - fabsf((float)(int32_t)(bits + quarter_turn) * per_quarter);
    return slope_x * dx + slope_y * dy;
}

/* inside 0..1, mean 0.5, variance 0.0268; changes by at most NOISE_MAX_SLOPE
 * per cell along an axis; exactly 0.5 at the lattice points. Needs finite
 * coordinates no larger than NOISE_COORD_LIMIT: NaN gives NaN, 2^31 and beyond
 * (infinity too) gives a value that is not finite. Never traps. */
NOISE_INLINE float noise2(float x, float y, uint32_t seed) {
    int32_t west = floor_to_i32(x), south = floor_to_i32(y);
    int32_t east = noise_next_cell(west), north = noise_next_cell(south);
    float from_west = x - (float)west, from_south = y - (float)south;
    float from_east = from_west - 1.0f, from_north = from_south - 1.0f;
    float sx = noise_fade(from_west), sy = noise_fade(from_south);
    float south_side = lerpf(noise_corner(hash2_u32(west, south, seed), from_west, from_south),
                             noise_corner(hash2_u32(east, south, seed), from_east, from_south), sx);
    float north_side = lerpf(noise_corner(hash2_u32(west, north, seed), from_west, from_north),
                             noise_corner(hash2_u32(east, north, seed), from_east, from_north), sx);
    return 0.5f + NOISE_GAIN * lerpf(south_side, north_side, sy);
}

/* `octaves` noise2 layers (fewer than 1 counts as 1), each at twice the
 * frequency and half the amplitude of the one before, scaled back to 0..1;
 * mean 0.5. The last octave samples at 2^(octaves - 1) times the
 * coordinate, and that must stay inside noise2's limit. */
NOISE_INLINE float fbm2(float x, float y, uint32_t seed, int32_t octaves) {
    float sum = 0.0f, amplitude = 1.0f, amplitude_sum = 0.0f, frequency = 1.0f;
    int32_t octave = 0;
    do {
        float shift = (float)octave;
        uint32_t octave_seed = seed + (uint32_t)octave * FBM_OCTAVE_SEED_STEP;
        sum += amplitude * noise2(x * frequency + shift * FBM_OCTAVE_SHIFT_X,
                                  y * frequency + shift * FBM_OCTAVE_SHIFT_Y, octave_seed);
        amplitude_sum += amplitude;
        amplitude *= FBM_GAIN;
        frequency *= FBM_LACUNARITY;
    } while (++octave < octaves);
    return sum / amplitude_sum;
}
#endif
