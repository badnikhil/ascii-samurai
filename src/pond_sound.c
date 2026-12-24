#include "pond_sound.h"

/* TASTE, all of it. How often a place of the map is tried: only one on a pond is heard, so a large
 * pond is livelier than a small one. */
#define PLOPS_PER_S 0.22f
#define LAPS_PER_S_MPS 7.0f
#define LAPS_FROM_MPS (-0.8f) /* of the mean wind at 10 m: a shore is never quite silent */
#define LAPS_PER_S_MOST 45.0f
#define PLOP_DB 62.0f
#define LAP_DB 54.0f

static bool is_pond_somewhere(PondSound *pond, const Sim *sim, const Surroundings *around,
                              Vec3 *out_at);
static void add_plop(PondSound *pond, const Ears *ears, Vec3 at, SoundStep *out);
static void add_lap(PondSound *pond, const Ears *ears, Vec3 at, SoundStep *out);

void pond_sound_init(PondSound *pond, uint32_t seed) {
    rng_seed(&pond->rng, seed);
}

void pond_sound_hear(PondSound *pond, const Sim *sim, const Surroundings *around, const Ears *ears,
                     SoundStep *out) {
    const float wind_mps = vec2_len(sim->wind.mean_mps);
    const float laps_per_s =
        clampf(LAPS_PER_S_MPS * (wind_mps - LAPS_FROM_MPS), 0, LAPS_PER_S_MOST);
    Vec3 at;
    if (rng_unit(&pond->rng) < PLOPS_PER_S * SIM_DT_S &&
        is_pond_somewhere(pond, sim, around, &at)) {
        add_plop(pond, ears, at, out);
    }
    if (rng_unit(&pond->rng) < laps_per_s * SIM_DT_S && is_pond_somewhere(pond, sim, around, &at)) {
        add_lap(pond, ears, at, out);
    }
}

static bool is_pond_somewhere(PondSound *pond, const Sim *sim, const Surroundings *around,
                              Vec3 *out_at) {
    const float x = (float)around->west_m + rng_range(&pond->rng, 0, SURROUNDINGS_SIDE - 1);
    const float y = (float)around->south_m + rng_range(&pond->rng, 0, SURROUNDINGS_SIDE - 1);
    *out_at = (Vec3){ x, y, terrain_height(&sim->terrain, x, y) };
    return surroundings_kind(around, (int32_t)x, (int32_t)y) == AROUND_POND;
}

/* the hollow behind what fell in closes: its bubble rings higher as it shrinks */
static void add_plop(PondSound *pond, const Ears *ears, Vec3 at, SoundStep *out) {
    SoundStrike *strike = sound_step_add(out);
    if (strike) {
        const float hz = rng_range(&pond->rng, 330, 560);
        const float level = rng_range(&pond->rng, 0.6f, 1.3f) * sound_pascals(PLOP_DB);
        *strike = (SoundStrike){ .is_choir = true,
                                 .rise_s = 0.004f,
                                 .tone_pa = sqrtf(2) * level,
                                 .tone_hz = hz,
                                 .tone_to_hz = 1.9f * hz,
                                 .hold_s = 0.045f,
                                 .tone_fade_s = 0.03f,
                                 .noise_pa = 0.35f * level,
                                 .noise_fade_s = 0.05f,
                                 .noise = { 700, 5000, 6000 } };
        ears_place(ears, at, strike);
    }
}

static void add_lap(PondSound *pond, const Ears *ears, Vec3 at, SoundStep *out) {
    SoundStrike *strike = sound_step_add(out);
    if (strike) {
        const float hz = rng_range(&pond->rng, 420, 1100);
        const float level = rng_range(&pond->rng, 0.3f, 1.3f) * sound_pascals(LAP_DB);
        *strike = (SoundStrike){ .is_choir = true,
                                 .rise_s = 0.012f,
                                 .tone_pa = sqrtf(2) * level,
                                 .tone_hz = hz,
                                 .tone_to_hz = rng_range(&pond->rng, 1.1f, 1.6f) * hz,
                                 .hold_s = 0.03f,
                                 .tone_fade_s = 0.02f,
                                 .noise_pa = 0.6f * level,
                                 .noise_fade_s = 0.06f,
                                 .noise = { 500, 3500, 5000 } };
        ears_place(ears, at, strike);
    }
}
