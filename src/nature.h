/* nature: what is heard of the sea, the rivers, the pond, the rain and the animals. Like hearing.h it only
 * reads the simulation, after each of its steps, and adds to the same SoundStep: after her own
 * sounds, which so are never the ones that find no room. Each part has its own random numbers. */
#ifndef NATURE_H
#define NATURE_H
#include "birds.h"
#include "hearing.h"
#include "insects.h"
#include "knocker_sound.h"
#include "pond_sound.h"
#include "rain_sound.h"
#include "river_sound.h"
#include "surf.h"
#include "surroundings.h"

typedef struct {
    Surroundings around;
    Surf surf;
    PondSound pond;
    RainSound rain;
    Insects insects;
    Birds birds;
    RiverSound river;
    KnockerSound knocker;
} Nature;

void nature_init(Nature *nature, const Sim *sim);
/* after hearing_step, into what it has written */
void nature_hear(Nature *nature, const HearingFrom *from, SoundStep *out);
#endif
