/* noise: value noise on the integer lattice and its fractal sum, in 0..1.
 * Coordinates are in lattice cells: divide metres by the feature size first.
 * The scalar forms are inline because many systems sample them per cell; a
 * whole row of a grid goes through the _row forms, which give the same bits
 * about four times faster. Only + - * / and integer maths: the same result on
 * every machine, at every optimisation level and vector width, as long as the
 * build never fuses a multiply with an add (-std=c99 keeps -ffp-contract=off)
 * and never uses -ffast-math. */
#ifndef NOISE_H
#define NOISE_H
#include <stdint.h>

#include "hash.h"
#include "vec.h"

/* 2^24: from here on a float has no fraction left and the noise is the bare
 * lattice value. Keep far below it: the fraction of a coordinate x is only as
 * fine as x * 2^-24. */
#define NOISE_COORD_LIMIT 16777216.0f
#define NOISE_MAX_SLOPE 1.875f /* largest change per cell along an axis: fade'(1/2) */
#define FBM_LACUNARITY 2.0f
#define FBM_GAIN 0.5f
/* each octave's lattice is moved by a different fraction of a cell. Value noise
 * is flat across its lattice lines; unmoved, every octave would share the base
 * octave's lines and the sum would have zero slope all along them. */
#define FBM_OCTAVE_SHIFT_X 0.6180340f
#define FBM_OCTAVE_SHIFT_Y 0.7548777f

/* PERF: gcc -O2 leaves a plain `static inline` noise2 out of line: a call per
 * sample and nothing hoisted out of a row loop. Forced in: noise2 11.7 -> 5.1
 * ns, fbm2 x4 57 -> 23 ns (make bench, 2026-12-23). */
#define NOISE_INLINE static inline __attribute__((always_inline))

typedef struct {
    float x0, y, dx; /* sample i is at (x0 + (float)i * dx, y) */
    uint32_t seed;
} NoiseRow;

/* out[i] == noise2 / fbm2 at sample i, bit for bit; `out` holds `count` floats */
void noise2_row(float *restrict out, int32_t count, NoiseRow row);
void fbm2_row(float *restrict out, int32_t count, NoiseRow row, int32_t octaves);

/* 6t^5 - 15t^4 + 10t^3: first and second derivative are zero at 0 and 1, so the
 * noise has no crease in value, slope or curvature at a lattice line. Written
 * as t^3 (1 + u (3 + 6u)), u = 1 - t, because this form stays inside 0..1 for
 * every float t in 0..1 (all 2^30 of them checked); the textbook Horner form
 * reaches 1.0000011 and would let the noise leave 0..1. */
static inline float noise_fade(float t) {
    float u = 1.0f - t, t_cubed = t * t * t;
    return t_cubed + t_cubed * (u * (3.0f + 6.0f * u));
}

/* floor, exact for |x| < 2^31 */
static inline int32_t noise_cell(float x) {
    int32_t truncated = (int32_t)x;
    return (int32_t)((uint32_t)truncated - (uint32_t)((float)truncated > x));
}

static inline int32_t noise_next_cell(int32_t cell) {
    return (int32_t)((uint32_t)cell + 1u);
}

/* 0..1 inclusive, mean 0.5, variance 0.0512; changes by at most NOISE_MAX_SLOPE
 * per cell along an axis. Needs finite coordinates no larger than
 * NOISE_COORD_LIMIT: NaN gives NaN, 2^31 and beyond (infinity too) gives a
 * value that is not finite. Never traps. */
NOISE_INLINE float noise2(float x, float y, uint32_t seed) {
    int32_t west = noise_cell(x), south = noise_cell(y);
    int32_t east = noise_next_cell(west), north = noise_next_cell(south);
    float sx = noise_fade(x - (float)west), sy = noise_fade(y - (float)south);
    float south_value = lerpf(hash_unit(west, south, seed), hash_unit(east, south, seed), sx);
    float north_value = lerpf(hash_unit(west, north, seed), hash_unit(east, north, seed), sx);
    return lerpf(south_value, north_value, sy);
}

/* `octaves` noise2 layers (fewer than 1 counts as 1), each at twice the
 * frequency and half the amplitude of the one before, scaled back to 0..1
 * inclusive; mean 0.5. The last octave samples at 2^(octaves - 1) times the
 * coordinate, and that must stay inside noise2's limit. */
NOISE_INLINE float fbm2(float x, float y, uint32_t seed, int32_t octaves) {
    float sum = 0.0f, amplitude = 1.0f, amplitude_sum = 0.0f, frequency = 1.0f;
    int32_t octave = 0;
    do {
        float shift = (float)octave;
        sum +=
            amplitude * noise2(x * frequency + shift * FBM_OCTAVE_SHIFT_X,
                               y * frequency + shift * FBM_OCTAVE_SHIFT_Y, seed + (uint32_t)octave);
        amplitude_sum += amplitude;
        amplitude *= FBM_GAIN;
        frequency *= FBM_LACUNARITY;
    } while (++octave < octaves);
    return sum / amplitude_sum;
}
#endif
