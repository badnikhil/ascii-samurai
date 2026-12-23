/* hash: stateless integer hashes. Draw code and banded passes take their
 * variation from these, never from a sim Rng, so the result depends only on
 * the cell and the salt. Integer arithmetic only: the same bits on every
 * machine and at every optimisation level. */
#ifndef HASH_H
#define HASH_H
#include <stdint.h>

#define HASH_MIX_MUL_1 0x7FEB352Du
#define HASH_MIX_MUL_2 0x846CA68Bu
/* 2^32 / golden ratio, prime: its multiples stay spread over the 32-bit ring.
 * Salts s and s + d give the same field moved north by (d * HASH_SALT_MUL)
 * rows: at least 765 000 rows for d up to 4 096, 11 500 for d up to 65 536. */
#define HASH_SALT_MUL 0x9E3779B1u
#define UNIT_BITS 24 /* a float holds 24 mantissa bits */
#define UNIT_STEP (1.0f / (float)(1 << UNIT_BITS))
#define UNIT_MAX (1.0f - UNIT_STEP) /* the largest value of unit_from_u32 */

/* bijective multiply-xorshift mix (the published "lowbias32" constants): one
 * flipped input bit flips 16 of the 32 output bits on average; 0 maps to 0 */
static inline uint32_t hash_u32(uint32_t x) {
    x ^= x >> 16;
    x *= HASH_MIX_MUL_1;
    x ^= x >> 15;
    x *= HASH_MIX_MUL_2;
    x ^= x >> 16;
    return x;
}

/* a lattice point (any int32, negative too) and a salt -> 32 well-mixed bits.
 * For a fixed (iy, salt) it is a bijection of ix; for a fixed (ix, salt) of iy. */
static inline uint32_t hash2_u32(int32_t ix, int32_t iy, uint32_t salt) {
    uint32_t row_key = hash_u32((uint32_t)iy + salt * HASH_SALT_MUL);
    return hash_u32((uint32_t)ix + row_key);
}

/* the top 24 bits as a float in [0, UNIT_MAX], always a multiple of UNIT_STEP */
static inline float unit_from_u32(uint32_t bits) {
    return (float)(int32_t)(bits >> (32 - UNIT_BITS)) * UNIT_STEP;
}

static inline float hash_unit(int32_t ix, int32_t iy, uint32_t salt) {
    return unit_from_u32(hash2_u32(ix, iy, salt));
}
#endif
