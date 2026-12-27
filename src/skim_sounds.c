#include "skim_sounds.h"

#include <math.h>

#include "struck.h"

#define TABLE_J 6.0f         /* the first touch of a good throw */
#define SLAP_PER_SPLASH 0.3f /* the drops that fall back, against the slap */

/* The slap is a flat face on water: hardly any tone, over in the few ms of the touch, bright. The
 * plop is the hole that closes over the stone, a bubble of some 7 mm: 3.26 m/s over its radius
 * (Minnaert 1933), and it is heard after the last touch has died. Levels are TASTE. */
static const StruckSound SLAP = { 620, 0.012f, 70, 0.0005f, 0.022f, 80, { 700, 7500, 40000 } };
static const StruckSound DROPS = { 0, 0, 0, 0.030f, 0.090f, 62, { 1800, 9000, 900 } };
static const StruckSound PLOP = { 460, 0.075f, 76, 0.012f, 0.080f, 64, { 350, 3200, 4000 } };

static void add(SkimSounds *sounds, const StruckSound *sound, float hard, const Ears *ears, Vec3 at,
                SoundStep *out);

void skim_sounds_init(SkimSounds *sounds, const Skim *skim, uint32_t seed) {
    sounds->touched = skim->touched;
    rng_seed(&sounds->rng, hash_u32(seed + 57));
}

void skim_sounds_hear(SkimSounds *sounds, const Skim *skim, const Ears *ears, SoundStep *out) {
    for (; sounds->touched != skim->touched; sounds->touched++) {
        const SkimTouch *touch = &skim->touches[sounds->touched % SKIM_TOUCHES];
        const float hard = touch->energy_j / TABLE_J;
        if (touch->sank) {
            add(sounds, &PLOP, fmaxf(hard, 0.35f), ears, touch->at, out);
        } else {
            add(sounds, &SLAP, hard, ears, touch->at, out);
            add(sounds, &DROPS, SLAP_PER_SPLASH * hard, ears, touch->at, out);
        }
    }
}

static void add(SkimSounds *sounds, const StruckSound *sound, float hard, const Ears *ears, Vec3 at,
                SoundStep *out) {
    SoundStrike *strike = sound_step_add(out);
    if (strike) {
        *strike = struck(&sounds->rng, sound, hard);
        ears_place(ears, at, strike);
    }
}
