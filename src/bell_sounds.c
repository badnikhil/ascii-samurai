#include "bell_sounds.h"

#include "hash.h"
#include "struck.h"

/* All levels TASTE, all fade times estimated: deep tones of a bell last longest. For a blow of
 * BELL_FULL_BLOW_J. The higher tones are what a small speaker plays. */
#define RINGS_S 6.5f
/* clang-format off */
static const StruckSound TONES[BELL_TONES] = {
    {  0, RINGS_S,        78, 0.004f, 0.01f, 0, { 0, 0, 0 } }, /* these two beat */
    {  0, RINGS_S,        78, 0.004f, 0.01f, 0, { 0, 0, 0 } },
    {  0, 0.50f * RINGS_S, 71, 0.003f, 0.01f, 0, { 0, 0, 0 } },
    {  0, 0.18f * RINGS_S, 68, 0.002f, 0.01f, 0, { 0, 0, 0 } },
};
static const StruckSound KNOCK = { 210, 0.045f, 76, 0.001f, 0.030f, 77, { 200, 2600, 48000 } };
/* clang-format on */

void bell_sounds_init(BellSounds *sounds, const Sim *sim) {
    *sounds = (BellSounds){ .heard = sim->bell.struck };
    rng_seed(&sounds->rng, hash_u32(sim_seed(sim) + 12));
}

void bell_sounds_hear(BellSounds *sounds, const Sim *sim, const Ears *ears, SoundStep *out) {
    const TempleBell *bell = &sim->bell;
    if (bell->struck == sounds->heard) {
        return;
    }
    sounds->heard = bell->struck;
    const float hard = bell->blow_j / BELL_FULL_BLOW_J;
    float deep_pa = 0;
    for (int32_t i = 0; i <= BELL_TONES; i++) {
        SoundStrike *strike = sound_step_add(out);
        if (!strike) {
            return;
        }
        *strike = struck(&sounds->rng, i < BELL_TONES ? &TONES[i] : &KNOCK, hard);
        if (i < BELL_TONES) { /* no blow is like another, but a bell has its own tones */
            strike->tone_hz = bell->tones_hz[i];
            deep_pa = i == 0 ? strike->tone_pa : deep_pa;
            strike->tone_pa = i == 1 ? deep_pa : strike->tone_pa;
        }
        ears_place(ears, bell->ring.at, strike);
    }
}

float bell_rings_for_s(void) {
    return RINGS_S * logf(1000);
}
