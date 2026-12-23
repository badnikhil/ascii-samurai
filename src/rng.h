/* rng: seeded xorshift32. Each system owns one, seeded from its own stream of
 * the world seed, so every run with the same seed is identical and no two
 * systems share a sequence. Advance it only in a step function; draw code
 * uses hash.h. */
#ifndef RNG_H
#define RNG_H
#include <math.h>
#include <stdint.h>

#include "hash.h"
#include "vec.h"

#define RNG_STREAM_SALT 0x9E3779B9u
/* xorshift32 never leaves state 0; the one seed that hashes to 0 starts here */
#define RNG_NONZERO_STATE 0x9E3779B9u
/* rng_gauss is bounded, because rng_unit never exceeds UNIT_MAX */
#define RNG_GAUSS_MAX 5.7682f /* sqrt(-2 ln(2^-24)) */

typedef struct {
    uint32_t state;
} Rng;

/* one id per system that owns an Rng. Append only, above RNG_STREAM_COUNT: an
 * id's position is what its sequence is derived from. */
typedef enum {
    RNG_STREAM_WORLD,
    RNG_STREAM_TERRAIN,
    RNG_STREAM_WIND,
    RNG_STREAM_BODIES,
    RNG_STREAM_GRASS,
    RNG_STREAM_HERO,
    RNG_STREAM_COUNT
} RngStream;

static inline uint32_t rng_nonzero(uint32_t bits) {
    return bits ? bits : RNG_NONZERO_STATE;
}

/* the seed of one system's generator: never zero, and different for every
 * stream of one world seed */
static inline uint32_t rng_stream_seed(uint32_t world_seed, RngStream stream) {
    return rng_nonzero(hash2_u32((int32_t)world_seed, (int32_t)stream, RNG_STREAM_SALT));
}

/* every seed, 0 included, gives a generator that runs */
static inline void rng_seed(Rng *r, uint32_t seed) {
    r->state = rng_nonzero(hash_u32(seed));
}

static inline uint32_t rng_u32(Rng *r) {
    uint32_t x = r->state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    r->state = x;
    return x;
}

/* [0, 1): at most UNIT_MAX */
static inline float rng_unit(Rng *r) {
    return unit_from_u32(rng_u32(r));
}

/* uniform from lo up to hi. With lo = 0 and hi below 2^24 the result is always
 * below hi (safe as an array index); otherwise rounding can return hi itself. */
static inline float rng_range(Rng *r, float lo, float hi) {
    return lerpf(lo, hi, rng_unit(r));
}

/* Box-Muller: two independent uniforms in [0, 1) -> one standard normal.
 * 1 - radius_unit is never 0, so the result is always finite. */
static inline float gauss_from_units(float radius_unit, float angle_unit) {
    return sqrtf(-2.0f * logf(1.0f - radius_unit)) * cosf(TAU_F * angle_unit);
}

/* standard normal (mean 0, variance 1), two draws per call; always finite,
 * magnitude at most RNG_GAUSS_MAX */
static inline float rng_gauss(Rng *r) {
    float radius_unit = rng_unit(r);
    return gauss_from_units(radius_unit, rng_unit(r));
}
#endif
