/* fall_sound: the roar of the waterfall, from how much water falls how far, and where she stands:
 * a deep one that carries, and the hiss of spray and bubbles near by. Behind the sheet the rock and
 * the water keep the bright part from her. */
#ifndef FALL_SOUND_H
#define FALL_SOUND_H
#include "ears.h"
#include "fall_force.h"
#include "hero.h"

/* writes the two beds of the fall; without one they are silent */
void fall_sound_hear(const FallWater *water, const Ears *ears, SoundBed *out_roar,
                     SoundBed *out_hiss);
#endif
