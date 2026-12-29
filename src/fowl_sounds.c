#include "fowl_sounds.h"

#include "struck.h"

#define HEARD_M 70.0f
#define CAWS 3 /* in the 1.65 s of a call: fowl_ground.c */
#define CAW_EVERY_S 0.55f

/* One beat of the wings is a puff of air through feathers: small quick wings rustle high, broad
 * slow ones sweep low. Levels and pitches by ear, from memory; nothing was measured. */
typedef struct {
    float db; /* at 1 m */
    float rise_s, fade_s;
    SoundNoise noise;
    int32_t beats; /* so many are heard */
} WingSound;
/* clang-format off */
static const WingSound WINGS[FOWL_KINDS] = {
    [FOWL_SPARROW] = { 63, 0.004f, 0.016f, { 900, 6500, 30000 }, 13 },
    [FOWL_CROW]    = { 66, 0.020f, 0.050f, { 260, 2600, 20000 }, 9 },
    [FOWL_HERON]   = { 69, 0.045f, 0.095f, { 130, 1300, 20000 }, 8 },
};
/* clang-format on */

void fowl_sounds_init(FowlSounds *sounds, const Sim *sim) {
    *sounds = (FowlSounds){ 0 };
    for (int32_t i = 0; i < sim->fowls.count; i++) {
        sounds->started[i] = sim->fowls.all[i].started;
        sounds->called[i] = sim->fowls.all[i].called;
    }
    rng_seed(&sounds->rng, hash_u32(sim_seed(sim) + 9));
}

static void hear_wings(FowlSounds *sounds, const Fowl *bird, const Ears *ears, SoundStep *out) {
    SoundStrike *strike = sound_step_add(out);
    if (!strike) {
        return;
    }
    const WingSound *wings = &WINGS[bird->kind];
    *strike = (SoundStrike){
        .is_choir = true,
        .delay_s = 0.03f * rng_unit(&sounds->rng),
        .rise_s = wings->rise_s,
        .noise_pa = sound_pascals(wings->db) * struck_varied(&sounds->rng, 0.3f),
        .noise_fade_s = wings->fade_s,
        .noise = wings->noise,
        .repeats = wings->beats,
        .repeat_s = struck_varied(&sounds->rng, 0.12f) / FOWL_BUILD[bird->kind].beats_hz,
        .repeat_gain = 0.88f,
    };
    ears_place(ears, bird->now.at, strike);
}

/* A voice full of overtones: the tone, the band in which it is loudest, and the rasp over both. */
static void hear_voice(FowlSounds *sounds, const Fowl *bird, const Ears *ears, SoundStep *out) {
    const bool is_crow = bird->kind == FOWL_CROW;
    const float pitch = struck_varied(&sounds->rng, 0.06f) * (is_crow ? 1 : 0.7f);
    static const struct {
        float from_hz, to_hz, db;
    } TONES[] = { { 520, 440, 66 }, { 1090, 940, 71 }, { 1620, 1400, 66 } };
    for (int32_t i = 0; i < 3; i++) {
        SoundStrike *strike = sound_step_add(out);
        if (!strike) {
            return;
        }
        *strike = (SoundStrike){
            .is_choir = true,
            .rise_s = 0.018f,
            .tone_pa = sqrtf(2) * sound_pascals(TONES[i].db),
            .tone_hz = pitch * TONES[i].from_hz,
            .tone_to_hz = pitch * TONES[i].to_hz,
            .hold_s = 0.19f,
            .tone_fade_s = 0.045f,
            .noise_pa = i == 1 ? sound_pascals(66) : 0,
            .noise_fade_s = 0.06f,
            .noise = { 800, 3000, 1400 }, /* few grains: it is hoarse */
            .repeats = is_crow ? CAWS - 1 : 0,
            .repeat_s = CAW_EVERY_S,
            .repeat_gain = 0.92f,
        };
        ears_place(ears, bird->now.at, strike);
    }
}

void fowl_sounds_hear(FowlSounds *sounds, const Sim *sim, const Ears *ears, SoundStep *out) {
    for (int32_t i = 0; i < sim->fowls.count; i++) {
        const Fowl *bird = &sim->fowls.all[i];
        const bool is_near = vec3_len(vec3_sub(bird->now.at, ears->at)) < HEARD_M;
        const bool is_frightened = sim->fowls.flocks[bird->flock].mood == FLOCK_BURSTS;
        if (bird->started != sounds->started[i] && is_near) {
            hear_wings(sounds, bird, ears, out);
            if (bird->kind == FOWL_HERON && is_frightened) {
                hear_voice(sounds, bird, ears, out);
            }
        }
        if (bird->called != sounds->called[i] && is_near) {
            hear_voice(sounds, bird, ears, out);
        }
        sounds->started[i] = bird->started;
        sounds->called[i] = bird->called;
    }
}
