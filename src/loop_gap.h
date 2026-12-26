/* loop_gap: how far two pictures of a film lie apart, for one that begins again after its end. */
#ifndef LOOP_GAP_H
#define LOOP_GAP_H
#include <stdint.h>

#define LOOP_SQUARE_PX 40

typedef struct {
    float mean, worst; /* 0..255: over the picture; of one square, whose signs may have moved */
    int32_t worst_x, worst_y;        /* the corner of that square, from the lower left */
    float first_bright, last_bright; /* mean of each picture */
} LoopGap;

/* width * height * 3 bytes each. The mean is over pixels; `worst` compares the brightness of
 * squares: rain never falls twice in the same place, but light has to come back. */
LoopGap loop_gap(const uint8_t *first, const uint8_t *last, int32_t width, int32_t height);
#endif
