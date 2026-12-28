/* wood_sounds: boards that a blade parts, and pieces of them that hit the ground. */
#ifndef WOOD_SOUNDS_H
#define WOOD_SOUNDS_H
#include "ears.h"
#include "rng.h"
#include "sim.h"
#include "sound.h"

typedef struct {
    Rng rng;
    uint32_t heard; /* of Wood.knocked */
    int32_t splashed; /* the same of HeroSwim.marked */
} WoodSounds;

void wood_sounds_init(WoodSounds *sounds, const Sim *sim);
void wood_sounds_hear(WoodSounds *sounds, const Sim *sim, const Ears *ears, SoundStep *out);
#endif
