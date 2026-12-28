#include "rain_sound.h"

#define DRY_MM_H 0.02f
/* The energy that rain brings down, per mm: 0.29 (1 - 0.72 exp(-0.05 R)) MJ/ha, R in mm/h (Brown
 * and Foster 1987, from memory). The power of its sound is taken to go with that: an assumption. */
#define ENERGY_LEAST 0.72f
#define ENERGY_GROWS_H_MM 0.05f
/* TASTE: a square metre of grass at 1 m in 10 mm/h, so that a downpour comes to some 60 dB */
#define RAIN_PA 0.0036f
/* TASTE: less than half of the true range in dB, or a light rain that is seen would not be heard */
#define RAIN_RANGE_POWER 0.45f
#define RAIN_FADES_MM_H 0.3f /* below that it goes to nothing */
#define TABLE_MM_H 10.0f
/* the knocks a second that one can tell apart: few crackle, many hiss */
#define KNOCKS_AT_TABLE 13000.0f
#define KNOCKS_POWER 1.5f
#define FEWEST_KNOCKS 60.0f
#define MIX_EVERY_STEPS 6

#define DROPS_PER_S_MM_H 1.6f /* heard one by one */
#define DROPS_PER_S_MOST 14.0f
#define DROPS_WITHIN_M 5.0f

#define WETS_S 15.0f
#define DRIES_S 70.0f
#define DRIPS_PER_S 5.0f /* tried places a second; only those under a roof or a tree drip */

typedef struct {
    float louder; /* power of the bed against grass */
    float low_hz, high_hz;
    /* one drop near by, at 1 m: its tone, if it has one, and its noise */
    float tone_hz, tone_fade_s, tone_db;
    float noise_fade_s, noise_db;
    SoundNoise noise;
} RainOn;

/* TASTE, all of it. On water it is the bubble that a drop takes down that rings. */
/* clang-format off */
static const RainOn ON[AROUND_KINDS] = {
    [AROUND_GRASS] = { 1.0f, 1100,  6500,    0, 0.010f,  0, 0.007f, 46, { 1200,  6000, SOUND_HZ } },
    [AROUND_SOIL]  = { 0.5f,  350,  2600,  210, 0.012f, 40, 0.007f, 45, {  350,  2400, SOUND_HZ } },
    [AROUND_STONE] = { 1.6f, 1500,  9000,    0, 0.010f,  0, 0.004f, 50, { 2200, 10000, SOUND_HZ } },
    [AROUND_ROOF]  = { 4.0f,  450,  4200,  950, 0.014f, 47, 0.006f, 49, {  700,  5000, SOUND_HZ } },
    [AROUND_TREE]  = { 2.0f, 1400,  7500,    0, 0.010f,  0, 0.009f, 48, { 1500,  7000, SOUND_HZ } },
    [AROUND_POND]  = { 1.4f, 2000, 10000, 2600, 0.011f, 48, 0.004f, 42, { 2500, 10000, SOUND_HZ } },
    [AROUND_SEA]   = { 1.4f, 2000, 10000, 2600, 0.011f, 45, 0.004f, 42, { 2500, 10000, SOUND_HZ } },
};
/* clang-format on */

static bool is_hard(AroundKind kind);
static void mix_around(RainSound *rain, const Surroundings *around, const Ears *ears);
static void add_square(RainMix *mix, const RainOn *on, float power, SoundSides sides);
static void hear_bed(const RainMix *mix, float mm_h, SoundBed *out);
static void hear_drops(RainSound *rain, const Sim *sim, const Surroundings *around,
                       const Ears *ears, float mm_h, SoundStep *out);
static void hear_drips(RainSound *rain, const Sim *sim, const Surroundings *around,
                       const Ears *ears, SoundStep *out);
static void add_drop(RainSound *rain, const Ears *ears, Vec3 at, AroundKind on, SoundStep *out);
static Vec3 place_near(RainSound *rain, const Sim *sim, const Ears *ears, float within_m);

void rain_sound_init(RainSound *rain, uint32_t seed) {
    *rain = (RainSound){ 0 };
    rng_seed(&rain->rng, seed);
}

void rain_sound_hear(RainSound *rain, const Sim *sim, const Surroundings *around, const Ears *ears,
                     SoundStep *out) {
    const Atmosphere *air = sim_atmosphere(sim);
    /* snow falls without a sound */
    const float liquid = clampf((air->temp_c - ATMOSPHERE_SNOW_BELOW_C) /
                                    (ATMOSPHERE_SLEET_BELOW_C - ATMOSPHERE_SNOW_BELOW_C),
                                0, 1);
    const float mm_h = air->rain_rate_mm_h * liquid;
    const bool rains = mm_h > DRY_MM_H;
    rain->wet += ((rains ? 1 : 0) - rain->wet) * SIM_DT_S / (rains ? WETS_S : DRIES_S);
    if (rains) {
        rain->mix_in_steps--;
        if (rain->mix_in_steps < 0) {
            mix_around(rain, around, ears);
            rain->mix_in_steps = MIX_EVERY_STEPS;
        }
        hear_bed(&rain->soft, mm_h, &out->bed[SOUND_BED_RAIN_SOFT]);
        hear_bed(&rain->hard, mm_h, &out->bed[SOUND_BED_RAIN_HARD]);
        hear_drops(rain, sim, around, ears, mm_h, out);
    }
    hear_drips(rain, sim, around, ears, out);
}

static bool is_hard(AroundKind kind) {
    return kind == AROUND_STONE || kind == AROUND_ROOF || kind == AROUND_POND || kind == AROUND_SEA;
}

static void mix_around(RainSound *rain, const Surroundings *around, const Ears *ears) {
    rain->soft = rain->hard = (RainMix){ 0 };
    for (int32_t y_m = around->south_m; y_m < around->south_m + SURROUNDINGS_SIDE; y_m++) {
        for (int32_t x_m = around->west_m; x_m < around->west_m + SURROUNDINGS_SIDE; x_m++) {
            const AroundKind kind = surroundings_kind(around, x_m, y_m);
            /* the roof is overhead, all else at her feet: both about a body away */
            const Vec3 way = { (float)x_m + 0.5f - ears->at.x, (float)y_m + 0.5f - ears->at.y,
                               STATURE_M };
            add_square(is_hard(kind) ? &rain->hard : &rain->soft, &ON[kind],
                       ON[kind].louder / vec3_dot(way, way), ears_sides(ears, way));
        }
    }
}

static void add_square(RainMix *mix, const RainOn *on, float power, SoundSides sides) {
    mix->left += power * sides.left * sides.left;
    mix->right += power * sides.right * sides.right;
    mix->low_hz += 2 * power * on->low_hz;
    mix->high_hz += 2 * power * on->high_hz;
}

static void hear_bed(const RainMix *mix, float mm_h, SoundBed *out) {
    const float power = mix->left + mix->right;
    if (power <= 0) {
        return;
    }
    const float share = mm_h / TABLE_MM_H;
    const float energy = share * (1 - ENERGY_LEAST * expf(-ENERGY_GROWS_H_MM * mm_h)) /
                         (1 - ENERGY_LEAST * expf(-ENERGY_GROWS_H_MM * TABLE_MM_H));
    const float fades = fminf(mm_h / RAIN_FADES_MM_H, 1);
    const float pa = RAIN_PA * powf(energy, 0.5f * RAIN_RANGE_POWER) * fades;
    out->pa = (SoundSides){ pa * sqrtf(mix->left), pa * sqrtf(mix->right) };
    out->noise = (SoundNoise){ mix->low_hz / power, mix->high_hz / power,
                               clampf(KNOCKS_AT_TABLE * powf(share, KNOCKS_POWER), FEWEST_KNOCKS,
                                      SOUND_HZ) };
    out->unrest = 0.15f; /* curtains of rain */
    out->unrest_hz = 0.3f;
}

static void hear_drops(RainSound *rain, const Sim *sim, const Surroundings *around,
                       const Ears *ears, float mm_h, SoundStep *out) {
    const float per_s = fminf(DROPS_PER_S_MM_H * mm_h, DROPS_PER_S_MOST);
    if (rng_unit(&rain->rng) < per_s * SIM_DT_S) {
        const Vec3 at = place_near(rain, sim, ears, DROPS_WITHIN_M);
        add_drop(rain, ears, at, surroundings_kind(around, (int32_t)at.x, (int32_t)at.y), out);
    }
}

/* big slow drops: they fall into the puddle that they have made */
static void hear_drips(RainSound *rain, const Sim *sim, const Surroundings *around,
                       const Ears *ears, SoundStep *out) {
    if (rng_unit(&rain->rng) >= DRIPS_PER_S * rain->wet * rain->wet * SIM_DT_S) {
        return;
    }
    const Vec3 at = place_near(rain, sim, ears, 2 * DROPS_WITHIN_M);
    const AroundKind above = surroundings_kind(around, (int32_t)at.x, (int32_t)at.y);
    if (above == AROUND_ROOF || above == AROUND_TREE) {
        add_drop(rain, ears, at, AROUND_POND, out);
    }
}

static void add_drop(RainSound *rain, const Ears *ears, Vec3 at, AroundKind kind, SoundStep *out) {
    SoundStrike *strike = sound_step_add(out);
    if (!strike) {
        return;
    }
    const RainOn *on = &ON[kind];
    /* few drops are big: two thirds of them are under the mean */
    const float size = fminf(-logf(1 - rng_unit(&rain->rng)), 2.5f);
    const float pitch = rng_range(&rain->rng, 0.75f, 1.35f);
    *strike = (SoundStrike){
        .is_choir = true,
        .delay_s = rng_range(&rain->rng, 0, SIM_DT_S),
        .rise_s = 0.0007f,
        .tone_pa = on->tone_db > 0 ? size * sound_pascals(on->tone_db) : 0,
        .tone_hz = on->tone_hz * pitch,
        .tone_fade_s = on->tone_fade_s,
        .noise_pa = size * sound_pascals(on->noise_db),
        .noise_fade_s = on->noise_fade_s,
        .noise = { on->noise.low_hz * pitch, on->noise.high_hz * pitch, on->noise.grains_per_s },
    };
    ears_place(ears, at, strike);
}

/* on the ground, evenly over the circle */
static Vec3 place_near(RainSound *rain, const Sim *sim, const Ears *ears, float within_m) {
    const float turn = rng_range(&rain->rng, 0, TAU_F);
    const float far_m = within_m * sqrtf(rng_unit(&rain->rng));
    const float x = terrain_clamp(ears->at.x + far_m * cosf(turn), sim->terrain.last_x_m);
    const float y = terrain_clamp(ears->at.y + far_m * sinf(turn), sim->terrain.last_y_m);
    return (Vec3){ x, y, terrain_height(&sim->terrain, x, y) };
}
