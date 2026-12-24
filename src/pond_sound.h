/* pond_sound: a still pond near by. Something jumps into it now and then, and wind makes it lap
 * at its edge; without either it is silent. */
#ifndef POND_SOUND_H
#define POND_SOUND_H
#include "ears.h"
#include "surroundings.h"

typedef struct {
    Rng rng;
} PondSound;

void pond_sound_init(PondSound *pond, uint32_t seed);
void pond_sound_hear(PondSound *pond, const Sim *sim, const Surroundings *around, const Ears *ears,
                     SoundStep *out);
#endif
