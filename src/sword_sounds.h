/* sword_sounds: her katana in the sheath, in the air and on what it meets, and her clothes when she
 * turns fast. */
#ifndef SWORD_SOUNDS_H
#define SWORD_SOUNDS_H
#include "ears.h"
#include "sim.h"

typedef struct {
    Rng rng;
    float out_m;    /* of the sheath, in the last step */
    bool is_out;    /* well out since the guard last clicked */
    Vec3 chest_fwd; /* where her chest faced then */
    int32_t cloth_in_steps;
} SwordSounds;

void sword_sounds_init(SwordSounds *sounds, const Sim *sim);
/* after each step of the simulation */
void sword_sounds_hear(SwordSounds *sounds, const Sim *sim, const Ears *ears, SoundStep *out);
/* A blade went through so many shoots of grass in this step; `at`: the middle of them.
 * Nothing calls it yet: it waits for grass that can be cut. */
void sword_sounds_mow(SwordSounds *sounds, Vec3 at, float shoots, const Ears *ears, SoundStep *out);
#endif
