/* thunder: what is heard of the strikes of a storm. Every piece of a bolt cracks at the same moment;
 * its sound comes when it has gone the way from there. So a near one is a crack that rolls away
 * into the clouds, and a far one a long rumble, late by three seconds for each kilometre. */
#ifndef THUNDER_H
#define THUNDER_H
#include "ears.h"
#include "rng.h"
#include "storm.h"

typedef struct {
    Rng rng;
} Thunder;

void thunder_init(Thunder *thunder, uint32_t seed);
void thunder_hear(Thunder *thunder, const Storm *storm, const Ears *ears, SoundStep *out);
#endif
