/* lamp_sounds: a wick that takes and a flame that is blown out, of the lamps in lamp_orders.h. */
#ifndef LAMP_SOUNDS_H
#define LAMP_SOUNDS_H
#include "ears.h"
#include "lamp_orders.h"
#include "rng.h"
#include "terrain.h"

typedef struct {
    Rng rng;
    double heard_s; /* the last step's moment: what was told after it is new */
} LampSounds;

typedef struct { /* borrowed for a call */
    const LampOrders *orders;
    const Terrain *terrain;
    double now_s;
} LampsHeard;

void lamp_sounds_init(LampSounds *sounds, uint32_t seed, double now_s);
void lamp_sounds_hear(LampSounds *sounds, const LampsHeard *lamps, const Ears *ears,
                      SoundStep *out);
#endif
