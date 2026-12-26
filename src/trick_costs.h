/* trick_costs: what each row of look_tricks.h costs in one place, found in a single run: the rows
 * are left out in turn for a few pictures each, and those are compared with the few just before
 * them, when all was there. ./game --headless --view world --costs --frames 960 --dump 1:x.ppm ...
 */
#ifndef TRICK_COSTS_H
#define TRICK_COSTS_H
#include <stdint.h>

#define TRICK_COSTS_ROUNDS 16 /* at most; more is not kept */

/* the rows that are off in that picture of the run */
uint32_t trick_costs_off(int32_t picture);
/* after it; card_ms is that of the picture before the last one, as glr_gpu_ms has it */
void trick_costs_note(int32_t picture, float card_ms, float processor_ms);
void trick_costs_print(void); /* a median of all rounds for each row */
#endif
