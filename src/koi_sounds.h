/* koi_sounds: her hand in the water, a fish that beats in it and falls back, and the drops. */
#ifndef KOI_SOUNDS_H
#define KOI_SOUNDS_H
#include "ears.h"
#include "koi_catch.h"

typedef struct {
    uint32_t heard[CATCH_EVENTS];
    Rng rng;
} KoiSounds;

void koi_sounds_init(KoiSounds *sounds, const KoiCatch *hand, uint32_t seed);
void koi_sounds_hear(KoiSounds *sounds, const KoiCatch *hand, const Ears *ears, SoundStep *out);
#endif
