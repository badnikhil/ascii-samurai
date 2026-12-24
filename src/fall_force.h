/* fall_force: what the water of the waterfall does to whoever is in it. In its pool and stream one
 * wades, slower the deeper it is; under the fall the weight of the water that breaks on head and
 * shoulders presses down; and a stone that flies into the sheet is taken along by it. The pool and
 * the stream below it are the only fresh water of the island that anybody feels so far. */
#ifndef FALL_FORCE_H
#define FALL_FORCE_H
#include "bodies.h"
#include "fall_flow.h"

typedef struct { /* borrowed for a call */
    const Waterfall *fall;
    const FallFlow *flow;
    const Terrain *terrain;
} FallWater;

/* the water over a point that is this high; 0: none */
float fall_depth_m(const FallWater *water, Vec3 at);
/* The force of the water that comes down on an upright body, newtons. Its feet are there; it is
 * stopped by whatever it strikes, so this is all the momentum that arrives in a second. */
float fall_weight_n(const FallWater *water, Vec3 feet, float radius_m, float height_m);
/* The fastest one can go through water of this depth with such a load, against the same pace on dry
 * ground: 1 on dry ground without any, never 0. */
float fall_pace_factor(float pace_mps, float depth_m, float weight_n);
/* takes the bodies along that are in the sheet, and holds up those in the pool; after bodies_step
 */
void fall_carry_bodies(const FallWater *water, Bodies *bodies, float dt_s);
#endif
