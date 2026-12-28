/* firework_sounds: the thud as a shell leaves its tube, the bang as it bursts, and the crackle of
 * some forms. Each comes when it has gone its way through the air: a second for 343 m, so the
 * stars are out before the bang is heard. */
#ifndef FIREWORK_SOUNDS_H
#define FIREWORK_SOUNDS_H
#include "ears.h"
#include "fireworks.h"
#include "rng.h"

typedef struct {
    Rng rng;
} FireworkSounds;

void firework_sounds_init(FireworkSounds *sounds, uint32_t seed);
void firework_sounds_hear(FireworkSounds *sounds, const Fireworks *all, const Ears *ears,
                          SoundStep *out);
#endif
