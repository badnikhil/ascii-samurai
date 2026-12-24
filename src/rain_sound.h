/* rain_sound: rain as it is heard where she stands. All the drops together are two beds of noise,
 * one of what falls on soft things and one of what falls on hard ones, mixed from what lies around
 * her; the nearest drops are heard one by one. After the rain it drips from roofs and trees. */
#ifndef RAIN_SOUND_H
#define RAIN_SOUND_H
#include "ears.h"
#include "surroundings.h"

typedef struct {
    float left, right;     /* power, against a square metre of grass 1 m off */
    float low_hz, high_hz; /* weighted by it */
} RainMix;

typedef struct {
    Rng rng;
    float wet; /* 0..1: what hangs on roofs and leaves */
    int32_t mix_in_steps;
    RainMix soft, hard;
} RainSound;

void rain_sound_init(RainSound *rain, uint32_t seed);
void rain_sound_hear(RainSound *rain, const Sim *sim, const Surroundings *around, const Ears *ears,
                     SoundStep *out);
#endif
