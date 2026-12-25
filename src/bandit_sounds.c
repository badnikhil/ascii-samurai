#include "bandit_sounds.h"

#include "struck.h"

#define RINGS 3
#define DULLER_ON_EARTH 0.35f /* soft ground holds the blade */

/* Taste, all of them. A body is soft and heavy: a low thud, then its clothes. A blade that nobody
 * holds rings freely, high; larger blades lower. */
/* clang-format off */
static const StruckSound
    THUD    = { 58, 0.085f, 82, 0.004f, 0.045f, 72, {  50,  420, 48000 } },
    CLOTHES = {  0, 0.010f,  0, 0.020f, 0.090f, 54, { 600, 4200, 14000 } },
    CLACK   = { 900, 0.006f, 58, 0.000f, 0.006f, 64, { 900, 8000, 48000 } };
/* clang-format on */
static const float RING_HZ[RINGS] = { 1480, 3310, 5720 }, RING_DB[RINGS] = { 58, 60, 53 };
static const float RING_S[RINGS] = { 0.55f, 0.34f, 0.18f };

static void add(BanditSounds *sounds, const StruckSound *sound, const BanditKnock *knock,
                const Ears *ears, SoundStep *out);

void bandit_sounds_init(BanditSounds *sounds, const Sim *sim) {
    *sounds = (BanditSounds){ .heard = sim->bandits.knocks };
    rng_seed(&sounds->rng, hash_u32(sim_seed(sim) + 5));
}

void bandit_sounds_hear(BanditSounds *sounds, const Sim *sim, PavedAt paved_at, const Ears *ears,
                        SoundStep *out) {
    const Bandits *bandits = &sim->bandits;
    if (bandits->knocks - sounds->heard > KNOCKS_MAX) {
        sounds->heard = bandits->knocks - KNOCKS_MAX;
    }
    for (; sounds->heard < bandits->knocks; sounds->heard++) {
        const BanditKnock *knock = &bandits->knock[sounds->heard % KNOCKS_MAX];
        if (!knock->is_blade) {
            add(sounds, &THUD, knock, ears, out);
            add(sounds, &CLOTHES, knock, ears, out);
            continue;
        }
        add(sounds, &CLACK, knock, ears, out);
        const Footing ground = footing_of_ground(sim, paved_at, knock->at);
        const bool is_hard = ground.kind == FOOTING_STONE || ground.kind == FOOTING_PEBBLES ||
                             ground.kind == FOOTING_WOOD;
        const float larger = bandit_blade_m(knock->kind) / BLADE_M;
        for (int32_t i = 0; i < RINGS; i++) {
            add(sounds,
                &(StruckSound){ .tone_hz = RING_HZ[i] / larger,
                                .tone_fade_s = RING_S[i] * (is_hard ? 1 : DULLER_ON_EARTH),
                                .tone_db = RING_DB[i] },
                knock, ears, out);
        }
    }
}

static void add(BanditSounds *sounds, const StruckSound *sound, const BanditKnock *knock,
                const Ears *ears, SoundStep *out) {
    SoundStrike *strike = sound_step_add(out);
    if (strike) {
        *strike = struck(&sounds->rng, sound, knock->hard);
        ears_place(ears, knock->at, strike);
    }
}
