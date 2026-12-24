/* river_sound: running water, heard from where it runs: a low rush, a brighter foam over it, and
 * single bubbles between the stones. It only reads the simulation. */
#ifndef RIVER_SOUND_H
#define RIVER_SOUND_H
#include "ears.h"
#include "rng.h"
#include "sim.h"
#include "sound.h"

typedef struct {
    Rng rng;
    int32_t next_row;     /* of the squares round her; one a step */
    Vec2 middle_m;        /* of those squares */
    SoundSides sum;       /* power, of the rows asked so far */
    SoundSides pa_at_1_m; /* what the last whole round gave, against a square metre 1 m away */
} RiverSound;

void river_sound_init(RiverSound *river, uint32_t seed);
void river_sound_hear(RiverSound *river, const Sim *sim, const Ears *ears, SoundStep *out);
/* of the rivers of the island: not its pond, not the sea */
bool river_runs_at(const Sim *sim, Vec2 at_m);
#endif
