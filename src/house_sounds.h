/* house_sounds: what is heard of a fire in the open (fire.h), which hisses in the rain, or else of
 * a house (house.h): its fire that crackles, its door that rolls in
 * the groove and knocks against the post, and its walls: from inside rain, wind and animals sound
 * dull and far, and from outside the fire does. An open door lets more of it through. It only
 * reads, after everything else has been heard, for it goes over what is in the step already. */
#ifndef HOUSE_SOUNDS_H
#define HOUSE_SOUNDS_H
#include "hearing.h"

typedef struct {
    Rng rng;
    float cracks_s; /* a log that splits cracks many times in a row: so long this one still does */
} HouseSounds;

void house_sounds_init(HouseSounds *sounds, const Sim *sim);
void house_sounds_hear(HouseSounds *sounds, const HearingFrom *from, SoundStep *out);
#endif
