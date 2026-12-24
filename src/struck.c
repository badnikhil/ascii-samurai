#include "struck.h"

#include <math.h>

/* TASTE: from the faintest touch to the hardest blow things have 6 parts in 10 of their true range
 * in dB, or whoever turns the sound up for the one is hit by the other. 1 is the true range. */
#define RANGE_POWER 0.6f
/* a harder blow is a shorter one: the time of a contact goes with v^(-1/5) (Hertz) */
#define SHORTER_POWER 0.2f
#define VARIES_PITCH 0.12f /* each way */
#define VARIES_LEVEL 0.25f
#define VARIES_FADE 0.2f

SoundStrike struck(Rng *rng, const StruckSound *sound, float hardness) {
    const float shorter = powf(fmaxf(hardness, 0.01f), SHORTER_POWER);
    const float level = powf(hardness, RANGE_POWER) * struck_varied(rng, VARIES_LEVEL);
    const float pitch = struck_varied(rng, VARIES_PITCH);
    SoundNoise noise = sound->noise;
    noise.low_hz *= pitch;
    noise.high_hz *= pitch * shorter;
    return (SoundStrike){
        .rise_s = sound->rise_s / shorter,
        .tone_pa = sound->tone_db > 0 ? sqrtf(2) * level * struck_pascals(sound->tone_db) : 0,
        .tone_hz = sound->tone_hz * struck_varied(rng, VARIES_PITCH),
        .tone_fade_s = sound->tone_fade_s,
        .noise_pa = sound->noise_db > 0 ? level * struck_pascals(sound->noise_db) : 0,
        .noise_fade_s = sound->noise_fade_s * struck_varied(rng, VARIES_FADE),
        .noise = noise,
    };
}

float struck_varied(Rng *rng, float by) {
    return 1 + rng_range(rng, -by, by);
}

float struck_pascals(float level_db) {
    return 20e-6f * powf(10, level_db / 20);
}
