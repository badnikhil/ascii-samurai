/* rng: seeded xorshift32. Each system owns one, so every run with the same seed
 * is identical. */
#ifndef RNG_H
#define RNG_H
#include <stdint.h>

typedef struct {
    uint32_t state;
} Rng;

static inline void rng_seed(Rng *r, uint32_t seed) {
    r->state = seed * 2654435761u + 1u;
}

static inline uint32_t rng_u32(Rng *r) {
    uint32_t x = r->state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    r->state = x;
    return x;
}

static inline float rng_unit(Rng *r) {
    return (float)(rng_u32(r) >> 8) * (1.0f / 16777216.0f);
} /* [0, 1) */
#endif
