/* deer_sounds: the hooves of the herd as they come down, and the short high call of the first that
 * takes fright. */
#ifndef DEER_SOUNDS_H
#define DEER_SOUNDS_H
#include "ears.h"
#include "footing.h"
#include "sim.h"

typedef struct {
    Rng rng;
    bool is_down[DEER_MAX][HOOF_COUNT];
    int32_t heard; /* of DeerHerd.calls */
} DeerSounds;

void deer_sounds_init(DeerSounds *sounds, const Sim *sim);
/* after each step of the simulation */
void deer_sounds_hear(DeerSounds *sounds, const Sim *sim, PavedAt paved_at, const Ears *ears,
                      SoundStep *out);
#endif
