/* lantern_swing: a paper lantern on its hook as the wind drives it: a stiff body with a weight,
 * that takes its time. For the picture alone, step by step with the simulation; look_lamps.c
 * keeps the state of each. */
#ifndef LANTERN_SWING_H
#define LANTERN_SWING_H
#include "vec.h"

typedef struct {
    Vec2 lean;  /* the way it leans, east and north, and how far: rad */
    Vec2 speed; /* rad/s */
} LanternSwing;

/* hangs still where a steady wind would hold it; air: at the lantern, m/s */
LanternSwing lantern_swing_held(Vec2 air_mps);
/* one step of the simulation; cord_m: from its middle up to the hook */
void lantern_swing_step(LanternSwing *swing, Vec2 air_mps, float cord_m);
/* where something below the hook is when the lantern leans so; from: its place from the hook */
Vec3 lantern_swing_turned(Vec2 lean, Vec3 from);
#endif
