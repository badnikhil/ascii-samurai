/* horse_sounds: the beat of its hooves by what they strike, its neigh and its snort; and her whistle
 * that calls it. */
#ifndef HORSE_SOUNDS_H
#define HORSE_SOUNDS_H
#include "ears.h"
#include "rng.h"
#include "sim.h"

typedef struct {
    int32_t beats, calls, snorts, whistles; /* so many were heard */
    float neighs_s, whistles_s;             /* since one began; below 0: none */
    Rng rng;
} HorseSounds;

void horse_sounds_init(HorseSounds *sounds, const Sim *sim);
void horse_sounds_hear(HorseSounds *sounds, const Sim *sim, const Ears *ears, SoundStep *out);
#endif
