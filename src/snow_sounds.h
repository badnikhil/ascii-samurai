/* snow_sounds: snow that slides off a roof, thuds down before the eaves, or falls off a bough. */
#ifndef SNOW_SOUNDS_H
#define SNOW_SOUNDS_H
#include "ears.h"
#include "rng.h"
#include "sim.h"
#include "sound.h"

typedef struct {
    Rng rng;
    uint32_t heard, slid; /* SnowAir.thudded and SnowRoofs.slid by then */
} SnowSounds;

void snow_sounds_init(SnowSounds *sounds, const Sim *sim);
/* adds what has come down since the last call; one call for each step */
void snow_sounds_hear(SnowSounds *sounds, const Sim *sim, const Ears *ears, SoundStep *out);
#endif
