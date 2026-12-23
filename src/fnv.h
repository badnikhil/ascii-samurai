/* fnv: 32-bit FNV-1a, the one hash behind every state hash (grid_hash, each
 * system's <sys>_hash, sim_hash). Start from FNV1A_OFFSET_BASIS and chain one
 * call per field. Hash fields, never a whole struct: padding bytes are not
 * state. Inline because most calls hash one 4- or 8-byte field. */
#ifndef FNV_H
#define FNV_H
#include <stddef.h>
#include <stdint.h>

#define FNV1A_OFFSET_BASIS 2166136261u
#define FNV1A_PRIME 16777619u

static inline uint32_t fnv1a_bytes(uint32_t hash, const void *data, size_t size) {
    const uint8_t *bytes = data;
    for (size_t i = 0; i < size; i++) {
        hash = (hash ^ bytes[i]) * FNV1A_PRIME;
    }
    return hash;
}
#endif
