/* hoof_sounds: a hoof that comes down, by what it strikes. */
#ifndef HOOF_SOUNDS_H
#define HOOF_SOUNDS_H
#include "ears.h"
#include "footing.h"
#include "struck.h"

typedef struct {
    Footing ground;
    float hardness; /* as for struck() */
    float size;     /* of the hoof against a deer's: a larger one sounds lower */
    Vec3 at;
} HoofBeat;

void hoof_sounds_add(Rng *rng, const HoofBeat *beat, const Ears *ears, SoundStep *out);
/* one sound of an animal; it never takes a voice from her */
void hoof_sounds_strike(Rng *rng, const StruckSound *sound, float hardness, Vec3 at,
                        const Ears *ears, SoundStep *out);
#endif
