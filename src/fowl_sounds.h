/* fowl_sounds: the birds one sees (fowl.h), heard: the clatter of wings as one takes off, a flock
 * all at once, the caw of a crow and the croak of a heron that is put up. */
#ifndef FOWL_SOUNDS_H
#define FOWL_SOUNDS_H
#include "ears.h"
#include "sim.h"

typedef struct {
    Rng rng;
    uint32_t started[FOWL_MAX], called[FOWL_MAX]; /* of Fowl: what has been heard already */
} FowlSounds;

void fowl_sounds_init(FowlSounds *sounds, const Sim *sim);
/* after each step of the simulation */
void fowl_sounds_hear(FowlSounds *sounds, const Sim *sim, const Ears *ears, SoundStep *out);
#endif
