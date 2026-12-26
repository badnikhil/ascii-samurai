/* knocker_sound: the water knocker: its tail on the stone, dry and hollow; the thin stream that
 * fills it, whose note rises as the air in the tube gets shorter; and what it pours into the pond.
 * It only reads the simulation. */
#ifndef KNOCKER_SOUND_H
#define KNOCKER_SOUND_H
#include "ears.h"
#include "rng.h"
#include "sound.h"
#include "water_knocker.h"

typedef struct {
    Rng rng;
} KnockerSound;

void knocker_sound_init(KnockerSound *sound, uint32_t seed);
void knocker_sound_hear(KnockerSound *sound, const WaterKnocker *knocker, const Ears *ears,
                        SoundStep *out);
#endif
