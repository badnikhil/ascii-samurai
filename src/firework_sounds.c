#include "firework_sounds.h"

#include "clock.h"

/* TASTE: levels at 100 m, and how they fall: slower than in air, as those of thunder.c, or a true
 * bang would drown all else and a far one could not be heard on a phone. So soft that the limiter
 * bends little of the last five, which are heard at once. */
#define THUD_PA 0.012f
#define BANG_PA 0.10f
#define BOOM_PA 0.034f
#define CRACKLE_PA 0.025f
#define LEVEL_AT_M 100.0f
#define LEVEL_POWER 0.7f
#define NEAREST_M 6.0f
#define HIGHEST_HZ_M 700000.0f /* what is high is scattered on the way: 7 kHz from 100 m */
#define CRACKLES_AFTER 0.55f   /* of burns_s */
#define CRACKLE_VOICES 4

static void add(FireworkSounds *sounds, const Ears *ears, Vec3 at, SoundStrike how,
                SoundStep *out) {
    SoundStrike *strike = sound_step_add(out);
    if (!strike) {
        return;
    }
    const Vec3 way = vec3_sub(at, ears->at);
    const float far_m = fmaxf(vec3_len(way), NEAREST_M);
    const float level =
        powf(LEVEL_AT_M / far_m, LEVEL_POWER) * rng_range(&sounds->rng, 0.85f, 1.15f);
    const SoundSides sides = ears_sides(ears, way);
    *strike = how;
    strike->noise.high_hz = fminf(how.noise.high_hz, HIGHEST_HZ_M / far_m);
    strike->gain = (SoundSides){ sides.left * level, sides.right * level };
}

static void hear_one(FireworkSounds *sounds, const Firework *one, const Ears *ears,
                     SoundStep *out) {
    static const SoundStrike THUD = { .rise_s = 0.004f, .tone_pa = 2 * THUD_PA, .tone_hz = 62,
                                      .tone_fade_s = 0.10f, .noise_pa = THUD_PA,
                                      .noise_fade_s = 0.12f, .noise = { 50, 900, SOUND_HZ } };
    static const SoundStrike BANG = { .rise_s = 0.0006f, .noise_pa = BANG_PA,
                                      .noise_fade_s = 0.055f, .noise = { 60, 7000, SOUND_HZ } };
    static const SoundStrike BOOM = { .rise_s = 0.012f, .tone_pa = BOOM_PA, .tone_hz = 48,
                                      .tone_fade_s = 0.22f, .noise_pa = BOOM_PA,
                                      .noise_fade_s = 0.55f, .noise = { 34, 420, SOUND_HZ } };
    const FireworkKind *kind = &FIREWORK_KINDS[one->form];
    const float to_tube_m = vec3_len(vec3_sub(one->from, ears->at));
    const float to_burst_m = vec3_len(vec3_sub(one->burst_at, ears->at));
    if (firework_is_heard(one, 0, to_tube_m, SIM_DT_S)) {
        add(sounds, ears, one->from, THUD, out);
    }
    if (firework_is_heard(one, one->flies_s, to_burst_m, SIM_DT_S)) {
        add(sounds, ears, one->burst_at, BANG, out);
        add(sounds, ears, one->burst_at, BOOM, out);
    }
    const float crackles_s = one->flies_s + CRACKLES_AFTER * kind->burns_s;
    if (kind->crackles && firework_is_heard(one, crackles_s, to_burst_m, SIM_DT_S)) {
        for (int32_t i = 0; i < CRACKLE_VOICES; i++) {
            const SoundStrike crackle = { .delay_s = rng_range(&sounds->rng, 0, 0.12f),
                                          .rise_s = 0.0004f, .noise_pa = CRACKLE_PA,
                                          .noise_fade_s = 0.006f,
                                          .noise = { 1500, 9000, SOUND_HZ }, .repeats = 28,
                                          .repeat_s = rng_range(&sounds->rng, 0.031f, 0.067f),
                                          .repeat_gain = 0.95f };
            add(sounds, ears, one->burst_at, crackle, out);
        }
    }
}

void firework_sounds_init(FireworkSounds *sounds, uint32_t seed) {
    rng_seed(&sounds->rng, seed);
}

void firework_sounds_hear(FireworkSounds *sounds, const Fireworks *all, const Ears *ears,
                          SoundStep *out) {
    for (uint32_t i = 0; i < FIREWORKS_KEPT && i < all->count; i++) {
        hear_one(sounds, &all->all[i], ears, out);
    }
}
