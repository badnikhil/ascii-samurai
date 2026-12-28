/* bell_sounds: the temple bell: the knock of the beam, and the tones it leaves, which die away over
 * half a minute; the deepest is two that beat against each other. */
#ifndef BELL_SOUNDS_H
#define BELL_SOUNDS_H
#include "ears.h"
#include "sim.h"

typedef struct {
    Rng rng;
    uint32_t heard; /* of TempleBell.struck */
} BellSounds;

void bell_sounds_init(BellSounds *sounds, const Sim *sim);
/* after each step of the simulation */
void bell_sounds_hear(BellSounds *sounds, const Sim *sim, const Ears *ears, SoundStep *out);
/* until the deepest tone has died away by 60 dB */
float bell_rings_for_s(void);
#endif
