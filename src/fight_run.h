/* fight_run: the weight in a run. With every foot that takes it the body sinks and springs up
 * again, the shoulders turn against the legs, and what the hands carry comes after, the heavier
 * the later. It follows the feet; walking there is none of it. */
#ifndef FIGHT_RUN_H
#define FIGHT_RUN_H
#include "fight_feet.h"

typedef struct {
    float share;                  /* 0 he walks .. 1 he runs */
    float beat_s;                 /* from the one foot that comes down to the next */
    float beat;                   /* 0 a foot came down .. 1 the next one does */
    int32_t side;                 /* the one that came down */
    float up_m, up_mps;           /* of the hips over where they would be */
    float chest_rad;              /* the shoulders against the hips */
    float carried_m, carried_mps; /* the sword over where the hands would have it */
} FighterRun;

/* carries: how well his arms can bear that sword, 1 for hers in her hands */
void fight_run_step(FighterRun *run, const FighterFoot foot[SIDE_COUNT], float mps, float carries,
                    float dt_s);
#endif
