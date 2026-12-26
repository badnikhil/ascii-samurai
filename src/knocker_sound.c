#include "knocker_sound.h"

#include <stddef.h>

#include "clock.h"
#include "physics_constants.h"
#include "struck.h"

/* The levels are TASTE, set beside those of a thrown stone; no measurement of a shishi-odoshi was
 * found. What rings: the wall of the culm, short because it is dry, and the air shut up in it. */
#define TABLE_MPS 2.0f /* the tail comes back as fast as that */
static const StruckSound WALL = { 690, 0.032f, 78, 0.0f, 0.006f, 74, { 700, 6000, 48000 } };
static const StruckSound AIR = { 235, 0.055f, 72, 0.001f, 0, 0, { 0, 0, 0 } };
static const StruckSound FRAME = { 170, 0.030f, 60, 0.002f, 0.012f, 56, { 200, 1800, 20000 } };
static const StruckSound STEEL = { 820, 0.020f, 68, 0.0f, 0.008f, 70, { 900, 9000, 48000 } };

#define STREAM_DB 47.0f   /* TASTE */
#define STREAM_KGPS 0.10f /* it holds for such a stream */
#define OPEN_END_M 0.018f /* the air of a pipe swings on a little before its mouth */
#define HOLLOW_M 0.58f
#define KG_PER_M 2.83f /* of water in it */
#define AIR_LEAST_M 0.12f
#define TRICKLES_PER_S 11.0f
#define TRICKLE_DB 45.0f
#define POUR_DB 58.0f
#define POUR_KG 0.05f     /* in one step */
#define POURS_EVERY 0.45f /* of the steps in which something comes down */

static void add_struck(KnockerSound *sound, const StruckSound *what, const KnockerBlow *blow,
                       const Ears *ears, SoundStep *out);
static void hear_stream(KnockerSound *sound, const WaterKnocker *k, const Ears *ears,
                        SoundStep *out);
static void add_drop(KnockerSound *sound, Vec3 at, float level_pa, const Ears *ears,
                     SoundStep *out);

void knocker_sound_init(KnockerSound *sound, uint32_t seed) {
    rng_seed(&sound->rng, seed);
}

void knocker_sound_hear(KnockerSound *sound, const WaterKnocker *knocker, const Ears *ears,
                        SoundStep *out) {
    if (!knocker->is_there) {
        return;
    }
    add_struck(sound, &WALL, &knocker->stone, ears, out);
    add_struck(sound, &AIR, &knocker->stone, ears, out);
    add_struck(sound, &FRAME, &knocker->frame, ears, out);
    add_struck(sound, &STEEL, &knocker->steel, ears, out);
    hear_stream(sound, knocker, ears, out);
    if (knocker->landed_kg > 0 && rng_unit(&sound->rng) < POURS_EVERY) {
        const float much = sqrtf(knocker->landed_kg / POUR_KG);
        add_drop(sound, knocker->landed_at, much * sound_pascals(POUR_DB), ears, out);
    }
}

static void add_struck(KnockerSound *sound, const StruckSound *what, const KnockerBlow *blow,
                       const Ears *ears, SoundStep *out) {
    SoundStrike *strike = blow->mps > 0.05f ? sound_step_add(out) : NULL;
    if (strike) {
        *strike = struck(&sound->rng, what, blow->mps / TABLE_MPS);
        ears_place(ears, blow->at, strike);
    }
}

static void hear_stream(KnockerSound *sound, const WaterKnocker *k, const Ears *ears,
                        SoundStep *out) {
    const Vec3 mouth = knocker_place(k, k->turn_rad, KNOCKER_LIP_M, 0);
    const Vec3 way = vec3_sub(mouth, ears->at);
    const SoundSides sides = ears_sides(ears, way);
    const float strong = sqrtf(k->stream_kgps / STREAM_KGPS);
    const float pa = strong * sound_pascals(STREAM_DB) / fmaxf(vec3_len(way), 0.5f);
    const float air_m = fmaxf(HOLLOW_M - k->water_kg / KG_PER_M, AIR_LEAST_M) + OPEN_END_M;
    const float ring_hz = SOUND_SPEED_MPS / (4 * air_m); /* shut at one end */
    out->bed[SOUND_BED_KNOCKER] = (SoundBed){ .pa = { pa * sides.left, pa * sides.right },
                                              .noise = { 100, 2500, 9000 },
                                              .unrest = 0.4f,
                                              .unrest_hz = 7,
                                              .ring_width_hz = 0.25f * ring_hz,
                                              .ring_hz = ring_hz };
    if (rng_unit(&sound->rng) < TRICKLES_PER_S * strong * SIM_DT_S) {
        add_drop(sound, mouth, sound_pascals(TRICKLE_DB), ears, out);
    }
}

/* the bubble that each drop shuts in rings, higher as it shrinks */
static void add_drop(KnockerSound *sound, Vec3 at, float level_pa, const Ears *ears,
                     SoundStep *out) {
    SoundStrike *strike = sound_step_add(out);
    if (!strike) {
        return;
    }
    const float hz = rng_range(&sound->rng, 420, 1500);
    const float level = level_pa * rng_range(&sound->rng, 0.5f, 1.4f);
    *strike = (SoundStrike){ .is_choir = true,
                             .rise_s = 0.004f,
                             .tone_pa = sqrtf(2) * level,
                             .tone_hz = hz,
                             .tone_to_hz = hz * rng_range(&sound->rng, 1.1f, 1.5f),
                             .hold_s = 0.018f,
                             .tone_fade_s = 0.022f,
                             .noise_pa = 0.6f * level,
                             .noise_fade_s = 0.05f,
                             .noise = { 600, 5500, 7000 } };
    ears_place(ears, at, strike);
}
