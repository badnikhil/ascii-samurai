/* arrow_sounds: her bow and what its arrows strike. */
#ifndef ARROW_SOUNDS_H
#define ARROW_SOUNDS_H
#include "ears.h"
#include "rng.h"
#include "sim.h"
#include "sound.h"

typedef struct {
    Rng rng;
    uint32_t shots, heard; /* of Archery.shots and Arrows.knocked */
} ArrowSounds;

void arrow_sounds_init(ArrowSounds *sounds, const Sim *sim);
void arrow_sounds_hear(ArrowSounds *sounds, const Sim *sim, const Ears *ears, SoundStep *out);
#endif
