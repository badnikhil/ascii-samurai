/* bamboo_sounds: culms that are cut, knock against each other, and hit the ground; leaves through
 * the air. */
#ifndef BAMBOO_SOUNDS_H
#define BAMBOO_SOUNDS_H
#include "ears.h"
#include "rng.h"
#include "sim.h"
#include "sound.h"

typedef struct {
    Rng rng;
    uint32_t heard; /* of Bamboo.knocked */
} BambooSounds;

void bamboo_sounds_init(BambooSounds *sounds, const Sim *sim);
void bamboo_sounds_hear(BambooSounds *sounds, const Sim *sim, const Ears *ears, SoundStep *out);
#endif
