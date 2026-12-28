#include "hoof_sounds.h"

#define DULLER_PER_GRASS_M 5.0f

/* Small and hard, so shorter and a little higher than a sole of straw; all levels are taste. */
/* clang-format off */
static const StruckSound HOOF_ON[FOOTING_KINDS] = {
    [FOOTING_SOIL]     = {  92, 0.030f, 63, 0.001f, 0.018f, 64, {  250,  2600, 12000 } },
    [FOOTING_SAND]     = {  70, 0.025f, 53, 0.008f, 0.050f, 61, {  500,  4500, 20000 } },
    [FOOTING_WET_SAND] = {  85, 0.028f, 59, 0.004f, 0.035f, 63, {  300,  2800, 12000 } },
    [FOOTING_STONE]    = { 620, 0.008f, 63, 0.000f, 0.008f, 69, {  900,  7500, 48000 } },
    [FOOTING_PEBBLES]  = { 480, 0.008f, 58, 0.002f, 0.050f, 67, { 1500,  8500,   900 } },
    [FOOTING_WOOD]     = { 210, 0.045f, 67, 0.001f, 0.014f, 66, {  400,  4200, 48000 } },
    [FOOTING_WATER]    = { 620, 0.025f, 59, 0.012f, 0.110f, 66, {  450,  5200,  2500 } },
    [FOOTING_SNOW]     = {  70, 0.030f, 50, 0.012f, 0.070f, 60, {  500,  3800,  3000 } },
};
static const StruckSound GRASS = { 0, 0.010f, 0, 0.010f, 0.055f, 58, { 1300, 6800, 2600 } };
/* clang-format on */

void hoof_sounds_add(Rng *rng, const HoofBeat *beat, const Ears *ears, SoundStep *out) {
    StruckSound hoof = HOOF_ON[beat->ground.kind];
    hoof.tone_hz /= beat->size;
    hoof.tone_fade_s *= beat->size;
    const float hardness = beat->hardness / (1 + DULLER_PER_GRASS_M * beat->ground.grass_m);
    hoof_sounds_strike(rng, &hoof, hardness, beat->at, ears, out);
    if (beat->ground.grass_m > 0) {
        hoof_sounds_strike(rng, &GRASS, beat->hardness, beat->at, ears, out);
    }
}

void hoof_sounds_strike(Rng *rng, const StruckSound *sound, float hardness, Vec3 at,
                        const Ears *ears, SoundStep *out) {
    SoundStrike *strike = sound_step_add(out);
    if (strike) {
        *strike = struck(rng, sound, hardness);
        strike->is_choir = true;
        ears_place(ears, at, strike);
    }
}
