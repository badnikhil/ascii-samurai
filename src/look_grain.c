#include "look_grain.h"

#include <math.h>
#include <stdlib.h>

#include "hash.h"
#include "vec.h"

static float value_noise(Vec2 at, int32_t cells);
static float stone_edge(Vec2 at, float *out_own);
static float unit_of(int32_t x, int32_t y, int32_t cells, uint32_t salt);

uint8_t *look_grain_make(void) {
    uint8_t *texels = malloc((size_t)GRAIN_TEXELS * GRAIN_TEXELS * 4);
    for (int32_t i = 0; texels && i < GRAIN_TEXELS * GRAIN_TEXELS; i++) {
        const Vec2 at = { ((float)(i % GRAIN_TEXELS) + 0.5f) / GRAIN_TEXELS,
                          ((float)(i / GRAIN_TEXELS) + 0.5f) / GRAIN_TEXELS };
        float rough = 0, own = 0, share = 0.5f;
        for (int32_t cells = 8; cells <= 128; cells *= 2, share /= 2) {
            rough += value_noise(at, cells) * share;
        }
        const float edge = stone_edge(at, &own);
        /* the sum of many lies near the middle: spread */
        const float parts[4] = { (rough - 0.48f) * 1.9f + 0.5f, value_noise(at, GRAIN_FINE), edge,
                                 own };
        for (int32_t k = 0; k < 4; k++) {
            texels[i * 4 + k] = (uint8_t)(clampf(parts[k], 0, 1) * UINT8_MAX);
        }
    }
    return texels;
}

/* between the numbers of cells x cells points; 0..1 */
static float value_noise(Vec2 at, int32_t cells) {
    const float x = at.x * (float)cells, y = at.y * (float)cells;
    const int32_t col = (int32_t)x, row = (int32_t)y;
    const float u = x - (float)col, v = y - (float)row, across = u * u * (3 - 2 * u);
    const uint32_t salt = (uint32_t)cells;
    const float low =
        lerpf(unit_of(col, row, cells, salt), unit_of(col + 1, row, cells, salt), across);
    const float high =
        lerpf(unit_of(col, row + 1, cells, salt), unit_of(col + 1, row + 1, cells, salt), across);
    return lerpf(low, high, v * v * (3 - 2 * v));
}

/* how much nearer the nearest of scattered points is than the next, in cells (Worley 1996) */
static float stone_edge(Vec2 at, float *out_own) {
    const float x = at.x * GRAIN_STONES, y = at.y * GRAIN_STONES;
    float nearest = 9, next = 9;
    for (int32_t i = 0; i < 25; i++) {
        const int32_t col = (int32_t)x + i % 5 - 2, row = (int32_t)y + i / 5 - 2;
        const float dx = (float)col + unit_of(col, row, GRAIN_STONES, 1) - x;
        const float dy = (float)row + unit_of(col, row, GRAIN_STONES, 2) - y;
        const float far = sqrtf(dx * dx + dy * dy);
        if (far < nearest) {
            next = nearest;
            nearest = far;
            *out_own = unit_of(col, row, GRAIN_STONES, 3);
        } else {
            next = fminf(next, far);
        }
    }
    return next - nearest;
}

static float unit_of(int32_t x, int32_t y, int32_t cells, uint32_t salt) {
    return (float)(hash2_u32(x & (cells - 1), y & (cells - 1), salt) >> 8) * (1.0f / 16777216.0f);
}
