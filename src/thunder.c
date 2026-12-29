#include "thunder.h"

#include <math.h>

#include "clock.h"
#include "hash.h"

#define PIECES_DOWN 9 /* of the bolt, from its foot up to the cloud */
#define PIECES 44     /* with those of its channel inside the cloud */
#define WANDERS_M 420.0f /* so far to each side of its straight way that channel bends */
/* TASTE: the level at 1 km, and how it falls: far slower than it does in air, or a far one could not
 * be heard in the rain and a near one, of many pieces at once, would be flattened by the limiter */
#define AT_1KM_PA 0.026f
#define LEVEL_POWER 0.5f
#define NEAREST_M 60.0f
#define IN_CLOUD_LEVEL 0.32f /* what the cloud lets out */
/* What is high is lost on the way, far more than still air takes: eddies scatter it. */
#define HIGHEST_HZ_M 900000.0f /* 9 kHz from 100 m, 900 Hz from a kilometre */
#define HIGH_LEAST_HZ 260.0f   /* no small speaker plays what is below */
#define LOWEST_HZ 32.0f
#define CRACK_S 0.09f /* how long one piece rings: near, and far, where its echoes run together */
#define ROLL_S 0.85f
#define CRACK_RISES_S 0.0008f
#define ROLL_RISES_S 0.11f
#define ROLLS_FROM_M 1100.0f

static Vec3 piece_at(const Strike *strike, int32_t piece);
static SoundStrike sound_of(Rng *rng, float far_m);

void thunder_init(Thunder *thunder, uint32_t seed) {
    rng_seed(&thunder->rng, seed);
}

void thunder_hear(Thunder *thunder, const Storm *storm, const Ears *ears, SoundStep *out) {
    for (uint32_t i = 0; i < STRIKES_KEPT && i < storm->count; i++) {
        const Strike *strike = &storm->strikes[i];
        for (int32_t k = strike->is_in_cloud ? PIECES_DOWN : 0; k < PIECES; k++) {
            const Vec3 way = vec3_sub(piece_at(strike, k), ears->at);
            const float far_m = vec3_len(way);
            if (!strike_is_heard(strike, far_m, SIM_DT_S)) {
                continue;
            }
            SoundStrike *sound = sound_step_add(out);
            if (sound) {
                *sound = sound_of(&thunder->rng, far_m);
                const float level = k < PIECES_DOWN ? 1 : IN_CLOUD_LEVEL;
                const SoundSides sides = ears_sides(ears, way);
                sound->gain = (SoundSides){ sides.left * level, sides.right * level };
            }
        }
    }
}

static Vec3 piece_at(const Strike *strike, int32_t piece) {
    if (piece < PIECES_DOWN) {
        return vec3_lerp(strike->foot, strike->cloud, (float)piece / PIECES_DOWN);
    }
    const float share = (float)(piece - PIECES_DOWN) / (PIECES - PIECES_DOWN);
    Vec3 at = vec3_lerp(strike->cloud, strike->cloud_end, share);
    at.x += WANDERS_M * share * (2 * hash_unit(piece, 0, strike->shape) - 1);
    at.y += WANDERS_M * share * (2 * hash_unit(piece, 1, strike->shape) - 1);
    return at;
}

/* as it is at her ears: its way is worked out here and not by ears_place */
static SoundStrike sound_of(Rng *rng, float far_m) {
    const float rolls = fminf(far_m / ROLLS_FROM_M, 1);
    const float level = powf(1000 / fmaxf(far_m, NEAREST_M), LEVEL_POWER);
    return (SoundStrike){
        .rise_s = lerpf(CRACK_RISES_S, ROLL_RISES_S, rolls),
        .noise_pa = AT_1KM_PA * level * rng_range(rng, 0.35f, 1.35f), /* so it rolls */
        .noise_fade_s = lerpf(CRACK_S, ROLL_S, rolls) * rng_range(rng, 0.7f, 1.3f),
        .noise = { LOWEST_HZ, clampf(HIGHEST_HZ_M / far_m, HIGH_LEAST_HZ, 9000), SOUND_HZ },
    };
}
