/* stone_sounds: the loose stones: one sound for each time they hit something, and the rumble of
 * those that roll. */
#ifndef STONE_SOUNDS_H
#define STONE_SOUNDS_H
#include "ears.h"
#include "footing.h"
#include "sim.h"

typedef struct {
    Rng rng;
    int32_t thrown;           /* Stones.thrown, in the last step */
    Vec3 vel_mps[STONES_MAX]; /* then, by their places in Stones.ids */
    int32_t roll_in_steps;
} StoneSounds;

void stone_sounds_init(StoneSounds *sounds, const Sim *sim);
/* after each step of the simulation; paved_at: NULL for none */
void stone_sounds_hear(StoneSounds *sounds, const Sim *sim, PavedAt paved_at, const Ears *ears,
                       SoundStep *out);
#endif
