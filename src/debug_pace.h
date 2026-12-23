/* debug_pace: the debug keys that act on the frame loop: pause, one step at a time,
 * slow motion. They decide how many steps a frame runs and never change the length of
 * a step, so a run is the same steps however it was watched. */
#ifndef DEBUG_PACE_H
#define DEBUG_PACE_H
#include <stdbool.h>
#include <stdint.h>

#include "input.h"
#include "timestep.h"

#define DEBUG_SLOW_MOTION 0.1 /* game seconds per second */

typedef struct {
    bool paused, slow;
} DebugPace;

/* The sim steps this display frame runs, in place of timestep_advance. Call it after the frame's
 * keys were read. A key that acts in a step (the step key, the hour keys, a place, ...) gets one at
 * once where steps are rare: while paused, when there is no other, and in slow motion. Game keys
 * pressed during a pause do nothing after it; one still down counts as held. */
int32_t debug_pace_steps(DebugPace *pace, InputState *input, Timestep *timestep, double elapsed_s);
const char *debug_pace_name(const DebugPace *pace); /* for the HUD */
#endif
