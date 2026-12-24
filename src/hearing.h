/* hearing: what she hears of the simulation, worked out after each of its steps as one SoundStep.
 * It only reads: a run is the same to the last bit with and without it.
 *
 * To add a sound that is over by itself: find out from the Sim, after the step, that it happened
 * (keep here what you must remember of the step before), then
 *     SoundStrike *strike = sound_step_add(out);
 *     if (strike) {
 *         *strike = (SoundStrike){ levels at 1 m, tone, noise, fades };
 *         ears_place(&ears, where_it_is, strike);
 *     }
 * footsteps.c is the example. A thing that rings in several tones is several strikes. To add one
 * that goes on: a value of SoundBedKind and a function like hear_wind. Sea, weather and animals
 * are in nature.h. */
#ifndef HEARING_H
#define HEARING_H
#include "footsteps.h"
#include "sim.h"
#include "sound.h"

typedef struct {
    Footsteps steps;
} Hearing;

typedef struct { /* borrowed for a call */
    const Sim *sim;
    Vec2 screen_right; /* as Ears.right */
    PavedAt paved_at;  /* or NULL */
} HearingFrom;

/* without a hero: a head's height over the middle of the ground */
Ears hearing_ears(const HearingFrom *from);
void hearing_init(Hearing *hearing, const Sim *sim);
/* after each step of the simulation; loudness is left 0 */
void hearing_step(Hearing *hearing, const HearingFrom *from, SoundStep *out);
#endif
