/* spill: water that has just run out of something and goes over the ground in a sheet. The puddles
 * (puddles.h) only know where water ends up; here it has a speed: between neighbouring cells it is
 * pushed by the difference of their levels and held back by the rough ground (Manning), so it runs
 * downhill, round what stands there, and fills the hollows on its way. Every step it is written
 * into the puddles, which mirror it, wet the ground and put fires out; once it stands still it is
 * theirs. */
#ifndef SPILL_H
#define SPILL_H
#include "puddles.h"

#define SPILL_CELLS 48 /* 12 m each way: what runs farther is gone */

typedef struct Spill { /* zeroed: none */
    bool runs;
    float quiet_s; /* so long nothing was poured */
    GroundCell from;
    float deep_m[SPILL_CELLS * SPILL_CELLS];
    float east_m3ps[SPILL_CELLS * SPILL_CELLS], north_m3ps[SPILL_CELLS * SPILL_CELLS];
} Spill;

/* onto the ground round a place; false: too far from her for the ground to be known */
bool spill_pour(Spill *spill, const Puddles *puddles, Vec2 at_m, float litres);
void spill_step(Spill *spill, Puddles *puddles, float dt_s);
uint32_t spill_hash(uint32_t hash, const Spill *spill); /* `hash` itself while none runs */
#endif
