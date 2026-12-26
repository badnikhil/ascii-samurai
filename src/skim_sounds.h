/* skim_sounds: a skipped stone on the water: a short wet slap for each touch, quieter with what it
 * left there, and a plop as it sinks. */
#ifndef SKIM_SOUNDS_H
#define SKIM_SOUNDS_H
#include "ears.h"
#include "rng.h"
#include "skim.h"

typedef struct {
    Rng rng;
    uint32_t touched; /* Skim.touched, in the last step */
} SkimSounds;

void skim_sounds_init(SkimSounds *sounds, const Skim *skim, uint32_t seed);
/* after each step of the simulation */
void skim_sounds_hear(SkimSounds *sounds, const Skim *skim, const Ears *ears, SoundStep *out);
#endif
