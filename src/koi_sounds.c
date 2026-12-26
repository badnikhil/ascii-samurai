#include "koi_sounds.h"

#include "struck.h"

/* What falls into water shuts a hollow behind it that rings: 3.26 m/s over its radius (Minnaert),
 * 1 cm for a hand, 2 mm for a drop. A wet fish slaps. The levels are TASTE. A row of zeros is not
 * heard. */
/* clang-format off */
static const StruckSound SOUND_OF[CATCH_EVENTS] = {
    [CATCH_HAND_IN] = {  330, 0.050f, 56, 0.012f, 0.090f, 58, { 400,  4200,  4000 } },
    [CATCH_CLOSED]  = {  280, 0.040f, 54, 0.015f, 0.120f, 58, { 350,  3600,  5000 } },
    [CATCH_CAUGHT]  = {  240, 0.050f, 58, 0.010f, 0.160f, 65, { 350,  4500,  7000 } },
    [CATCH_BEATS]   = {  170, 0.018f, 58, 0.001f, 0.030f, 63, { 500,  5000, 12000 } },
    [CATCH_SLIPPED] = {  190, 0.018f, 56, 0.001f, 0.035f, 62, { 600,  6000, 12000 } },
    [CATCH_SPLASH]  = {  210, 0.080f, 70, 0.008f, 0.260f, 74, { 300,  5000,  9000 } },
    [CATCH_FREED]   = {  300, 0.040f, 48, 0.030f, 0.140f, 52, { 350,  3000,  3000 } },
    [CATCH_DRIP]    = { 1600, 0.022f, 50, 0.001f, 0.010f, 40, { 900,  6000,  3000 } },
};
/* clang-format on */

void koi_sounds_init(KoiSounds *sounds, const KoiCatch *hand, uint32_t seed) {
    rng_seed(&sounds->rng, seed);
    for (int32_t i = 0; i < CATCH_EVENTS; i++) {
        sounds->heard[i] = hand->events[i].count;
    }
}

void koi_sounds_hear(KoiSounds *sounds, const KoiCatch *hand, const Ears *ears, SoundStep *out) {
    for (int32_t i = 0; i < CATCH_EVENTS; i++) {
        const CatchEvent *event = &hand->events[i];
        if (event->count == sounds->heard[i]) {
            continue;
        }
        sounds->heard[i] = event->count;
        SoundStrike *strike = sound_step_add(out);
        if (strike) {
            *strike = struck(&sounds->rng, &SOUND_OF[i], 0.3f + 0.7f * event->hard);
            strike->is_choir = i == CATCH_DRIP;
            ears_place(ears, event->at, strike);
        }
    }
}
