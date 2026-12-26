#include "loop_gap.h"

#include <math.h>
#include <stdlib.h>

#define RGB 3

static LoopGap square_gap(const uint8_t *first, const uint8_t *last, int32_t across,
                          int32_t row_bytes);

LoopGap loop_gap(const uint8_t *first, const uint8_t *last, int32_t width, int32_t height) {
    LoopGap whole = { 0 };
    int32_t squares = 0;
    for (int32_t y = 0; y + LOOP_SQUARE_PX <= height; y += LOOP_SQUARE_PX) {
        for (int32_t x = 0; x + LOOP_SQUARE_PX <= width; x += LOOP_SQUARE_PX) {
            const size_t at = ((size_t)y * (size_t)width + (size_t)x) * RGB;
            const LoopGap one = square_gap(first + at, last + at, LOOP_SQUARE_PX, width * RGB);
            whole.mean += one.mean;
            whole.first_bright += one.first_bright;
            whole.last_bright += one.last_bright;
            squares++;
            if (one.worst > whole.worst) {
                whole.worst = one.worst;
                whole.worst_x = x;
                whole.worst_y = y;
            }
        }
    }
    const float share = squares > 0 ? 1 / (float)squares : 0;
    whole.mean *= share;
    whole.first_bright *= share;
    whole.last_bright *= share;
    return whole;
}

static LoopGap square_gap(const uint8_t *first, const uint8_t *last, int32_t across,
                          int32_t row_bytes) {
    int32_t apart = 0, first_sum = 0, last_sum = 0;
    for (int32_t y = 0; y < across; y++) {
        for (int32_t i = 0; i < across * RGB; i++) {
            const int32_t a = first[y * row_bytes + i], b = last[y * row_bytes + i];
            apart += abs(a - b);
            first_sum += a;
            last_sum += b;
        }
    }
    const float share = 1 / (float)(across * across * RGB);
    return (LoopGap){ .mean = (float)apart * share,
                      .worst = (float)abs(first_sum - last_sum) * share,
                      .first_bright = (float)first_sum * share,
                      .last_bright = (float)last_sum * share };
}
