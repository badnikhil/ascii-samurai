/* bandit_sounds: men who come down on the ground, and their swords that ring on it. */
#ifndef BANDIT_SOUNDS_H
#define BANDIT_SOUNDS_H
#include "ears.h"
#include "footing.h"
#include "sim.h"

typedef struct {
    Rng rng;
    int32_t heard; /* of Bandits.knocks */
} BanditSounds;

void bandit_sounds_init(BanditSounds *sounds, const Sim *sim);
/* after each step of the simulation */
void bandit_sounds_hear(BanditSounds *sounds, const Sim *sim, PavedAt paved_at, const Ears *ears,
                        SoundStep *out);
#endif
