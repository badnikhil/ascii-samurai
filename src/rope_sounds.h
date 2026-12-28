/* rope_sounds: what is heard of the rope bridge: its ropes that creak on their posts as their load
 * changes, one that parts, planks that strike the ground or each other. */
#ifndef ROPE_SOUNDS_H
#define ROPE_SOUNDS_H
#include "ears.h"
#include "sim.h"

typedef struct {
    Rng rng;
    uint32_t heard;     /* of RopeBridge.said */
    float quiet_s;      /* until the next creak: one goes on for a while */
} RopeSounds;

void rope_sounds_init(RopeSounds *sounds, const Sim *sim);
/* after each step of the simulation */
void rope_sounds_hear(RopeSounds *sounds, const RopeBridge *bridge, const Ears *ears, SoundStep *out);
#endif
