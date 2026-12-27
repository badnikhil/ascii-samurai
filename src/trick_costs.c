#include "trick_costs.h"

#include <stdio.h>
#include <stdlib.h>

#include "look_tricks.h"

#define BLOCK 5 /* pictures in the same state: the first two belong to the change */
#define SETTLES 2
#define COUNTED (BLOCK - SETTLES)
#define ROUND (LOOK_TRICK_COUNT * 2 * BLOCK)

enum { CARD, PROCESSOR, BOTH };

static struct {
    float sum[2][BOTH]; /* of the block with everything and the one without the row */
    float cost[LOOK_TRICK_COUNT][BOTH][TRICK_COSTS_ROUNDS];
    int32_t rounds;
} C;

static float median(float *of, int32_t count);
static int smaller_first(const void *a, const void *b);

uint64_t trick_costs_off(int32_t picture) {
    const int32_t block = picture % ROUND / BLOCK;
    return block % 2 == 0 ? 0 : UINT64_C(1) << (block / 2);
}

void trick_costs_note(int32_t picture, float card_ms, float processor_ms) {
    const int32_t round = picture / ROUND, block = picture % ROUND / BLOCK, in = picture % BLOCK;
    if (round >= TRICK_COSTS_ROUNDS) {
        return;
    }
    float *sum = C.sum[block % 2];
    if (in == 0) {
        sum[CARD] = sum[PROCESSOR] = 0;
    }
    if (in >= SETTLES) {
        sum[CARD] += card_ms;
        sum[PROCESSOR] += processor_ms;
    }
    if (in == BLOCK - 1 && block % 2 == 1) {
        for (int32_t i = 0; i < BOTH; i++) {
            C.cost[block / 2][i][round] = (C.sum[0][i] - C.sum[1][i]) / COUNTED;
        }
        C.rounds = block / 2 == LOOK_TRICK_COUNT - 1 ? round + 1 : C.rounds;
    }
}

void trick_costs_print(void) {
    if (C.rounds == 0) {
        printf("costs: at least %d pictures are needed\n", ROUND);
        return;
    }
    printf("%-10s %6s %9s   ms, %d rounds\n", "row", "card", "processor", C.rounds);
    for (int32_t i = 0; i < LOOK_TRICK_COUNT; i++) {
        printf("%-10s %6.2f %9.2f\n", look_trick_name(i), (double)median(C.cost[i][CARD], C.rounds),
               (double)median(C.cost[i][PROCESSOR], C.rounds));
    }
}

static float median(float *of, int32_t count) {
    qsort(of, (size_t)count, sizeof *of, smaller_first);
    return 0.5f * (of[(count - 1) / 2] + of[count / 2]);
}

static int smaller_first(const void *a, const void *b) {
    const float x = *(const float *)a, y = *(const float *)b;
    return (x > y) - (x < y);
}
