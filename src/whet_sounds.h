/* whet_sounds: steel on a wet stone, and the water. The stone lies against the whole breadth of the
 * blade and damps it: it never rings. A stroke that flows is one long even breath of fine grains;
 * dry, too steep or too fast it is coarse and breaks up. */
#ifndef WHET_SOUNDS_H
#define WHET_SOUNDS_H
#include "ears.h"
#include "rng.h"
#include "sound.h"
#include "whetstone.h"

typedef struct {
    Rng rng;
    int32_t rubs_in_steps, runs_in_steps;
} WhetSounds;

void whet_sounds_init(WhetSounds *sounds, uint32_t seed);
/* after each step of the simulation */
void whet_sounds_hear(WhetSounds *sounds, const Whetstone *whet, const Ears *ears, SoundStep *out);
#endif
