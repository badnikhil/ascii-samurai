#include "insects.h"

/* Dolbear 1897, "The cricket as a thermometer": T = 50 + (N - 40) / 4, T in Fahrenheit, N chirps a
 * minute. For a tree cricket, Oecanthus; one of that genus (kantan) lives in Japan. That the pulses
 * within a chirp follow the same law is an assumption, as is the pitch that rises a little. */
#define CHIRPS_PER_MIN_C 7.2f
#define CHIRPS_PER_MIN_AT_0_C (-32.0f)
#define SONG_TABLE_C 25.0f
#define PITCH_PER_C 0.011f
/* below 13 C such crickets are quoted to stop */
#define CRICKET_SILENT_C 12.0f
#define CRICKET_WARM_C 17.0f
#define CICADA_SILENT_C 22.0f
#define CICADA_WARM_C 27.0f

/* the wind at 10 m, and the rain, that silence them; TASTE */
#define CALM_MPS 5.0f
#define TOO_WINDY_MPS 10.0f
#define TOO_WET_MM_H 0.2f /* less than a drizzle, which has 0.5 */
/* sines of the height of the sun */
#define CRICKET_DAY_SIN 0.05f
#define CRICKET_NIGHT_SIN (-0.08f)
#define CICADA_DAY_SIN 0.25f

/* the crickets near her: at most one on each square */
#define SQUARE_M 9.0f
#define SQUARES_EACH_WAY 3
#define CRICKETS_PER_SQUARE 0.42f
#define PERCH_M 0.15f
#define BOUT_S 17.0f /* so long it sings or rests at a time ... */
#define SINGS 0.75f  /* ... and this part of all bouts */
#define VARIES_CHIRP 0.12f
#define VARIES_SINGER 0.09f
/* a cricket hears her feet from so far, more the faster she goes */
#define HUSH_M 1.2f
#define HUSH_M_MPS 1.5f
#define HUSH_S 5.0f
#define HUSH_VARIES_S 6.0f

/* TASTE: levels, far below what a cricket does at 1 m (a tree cricket is quoted with 70 dB and
 * more), so that the wind stays in front */
#define FAR_CRICKETS_DB 47.0f
#define FAR_CRICKETS_HZ 4100.0f
#define FAR_CRICKETS_WIDE_HZ 420.0f
#define CICADAS_DB 36.0f
#define CICADAS_HZ 5200.0f
#define CICADAS_WIDE_HZ 1500.0f
#define CICADAS_GRAINS_PER_S 900.0f /* the sizzle of a frying pan */
#define CICADAS_SWELL_S 5.0f

typedef struct {       /* at SONG_TABLE_C */
    float chirps_part; /* of what the tree cricket chirps */
    int32_t pulses;
    float pulse_s, hz, db;
    float pulse_gain; /* each pulse against the one before */
} CricketSong;

/* From memory of how they sound, no recordings were measured: TASTE. */
/* clang-format off */
static const CricketSong SONGS[] = {
    { 1.00f,  8, 0.021f, 2900, 66, 1.00f }, /* tree cricket: even chirps */
    { 0.62f,  5, 0.040f, 3900, 67, 0.93f }, /* field cricket: koro-koro */
    { 0.42f, 17, 0.024f, 4350, 63, 1.03f }, /* bell cricket: riin, riin, swelling */
};
/* clang-format on */
#define SONG_COUNT ((int32_t)(sizeof SONGS / sizeof SONGS[0]))

/* what the hash of a square is asked for */
enum { ASK_LIVES = 0x51, ASK_SONG, ASK_EAST, ASK_NORTH, ASK_OWN, ASK_BOUT };

static float season(const SimClock *clock, int32_t from, int32_t full, int32_t fading, int32_t to);
static float fair_enough(const Sim *sim);
static float smooth_part(float from, float to, float value);
static void hear_cricket(Insects *insects, const Sim *sim, const Ears *ears, int32_t ix, int32_t iy,
                         float out_part, SoundStep *out);
static bool sings_now(const Sim *sim, int32_t ix, int32_t iy, float out_part);
static bool has_grass(const Grass *grass, Vec2 at_m);
static void add_chirp(Insects *insects, const Sim *sim, const Ears *ears, Vec3 at, float own,
                      const CricketSong *song, SoundStep *out);
static void hear_far_crickets(const Sim *sim, float out_part, SoundBed *out);
static void hear_cicadas(Insects *insects, const Sim *sim, SoundBed *out);

void insects_init(Insects *insects, uint32_t seed) {
    *insects = (Insects){ 0 };
    rng_seed(&insects->rng, seed);
}

void insects_hear(Insects *insects, const Sim *sim, const Ears *ears, SoundStep *out) {
    const float crickets = insects_crickets_out(sim);
    const int32_t mx = (int32_t)floorf(ears->at.x / SQUARE_M);
    const int32_t my = (int32_t)floorf(ears->at.y / SQUARE_M);
    for (int32_t iy = my - SQUARES_EACH_WAY; iy <= my + SQUARES_EACH_WAY && crickets > 0; iy++) {
        for (int32_t ix = mx - SQUARES_EACH_WAY; ix <= mx + SQUARES_EACH_WAY; ix++) {
            hear_cricket(insects, sim, ears, ix, iy, crickets, out);
        }
    }
    hear_far_crickets(sim, crickets, &out->bed[SOUND_BED_CRICKETS]);
    hear_cicadas(insects, sim, &out->bed[SOUND_BED_CICADAS]);
}

float insects_crickets_out(const Sim *sim) {
    const SimClock *clock = &sim->clock;
    const float dark = smooth_part(CRICKET_DAY_SIN, CRICKET_NIGHT_SIN, sim->sky.sun_dir.z);
    const float warm = smooth_part(CRICKET_SILENT_C, CRICKET_WARM_C, sim->atmosphere.temp_c);
    return season(clock, 120, 215, 280, 330) * dark * warm * fair_enough(sim);
}

/* in Japan from the end of the rains in early July to the middle of September */
float insects_cicadas_out(const Sim *sim) {
    const float light = smooth_part(0, CICADA_DAY_SIN, sim->sky.sun_dir.z);
    const float warm = smooth_part(CICADA_SILENT_C, CICADA_WARM_C, sim->atmosphere.temp_c);
    return season(&sim->clock, 178, 205, 235, 262) * light * warm * fair_enough(sim);
}

float insects_chirps_per_min(float temp_c) {
    return fmaxf(CHIRPS_PER_MIN_C * temp_c + CHIRPS_PER_MIN_AT_0_C, 0);
}

/* 0 up to the first day and from the last on, 1 between the two in the middle */
static float season(const SimClock *clock, int32_t from, int32_t full, int32_t fading, int32_t to) {
    const float day = (float)clock->day_of_year;
    return smooth_part((float)from, (float)full, day) * smooth_part((float)to, (float)fading, day);
}

static float fair_enough(const Sim *sim) {
    return smooth_part(TOO_WINDY_MPS, CALM_MPS, vec2_len(sim->wind.mean_mps)) *
           clampf(1 - sim->atmosphere.rain_rate_mm_h / TOO_WET_MM_H, 0, 1);
}

/* 0 at `from`, 1 at `to`, whichever is the larger */
static float smooth_part(float from, float to, float value) {
    const float part = clampf((value - from) / (to - from), 0, 1);
    return part * part * (3 - 2 * part);
}

static void hear_cricket(Insects *insects, const Sim *sim, const Ears *ears, int32_t ix, int32_t iy,
                         float out_part, SoundStep *out) {
    Cricket *cricket = &insects->crickets[iy & (CRICKET_SQUARES - 1)][ix & (CRICKET_SQUARES - 1)];
    const float own = hash_unit(ix, iy, ASK_OWN);
    if (cricket->ix != ix || cricket->iy != iy) {
        *cricket = (Cricket){ .ix = ix, .iy = iy, .song = own };
    }
    const Vec2 at = { ((float)ix + hash_unit(ix, iy, ASK_EAST)) * SQUARE_M,
                      ((float)iy + hash_unit(ix, iy, ASK_NORTH)) * SQUARE_M };
    const Vec3 goes = sim_hero_motion(sim).vel;
    const float hush_m = HUSH_M + HUSH_M_MPS * vec3_len(goes);
    if (vec2_len(vec2_sub(at, (Vec2){ ears->at.x, ears->at.y })) < hush_m) {
        cricket->hushed_s = HUSH_S + HUSH_VARIES_S * own;
    }
    cricket->hushed_s -= SIM_DT_S;
    if (cricket->hushed_s > 0 || !sings_now(sim, ix, iy, out_part) || !has_grass(&sim->grass, at)) {
        return;
    }
    const CricketSong *song = &SONGS[hash2_u32(ix, iy, ASK_SONG) % (uint32_t)SONG_COUNT];
    const float per_s = insects_chirps_per_min(sim->atmosphere.temp_c) / 60 * song->chirps_part *
                        (1 + VARIES_SINGER * (2 * own - 1));
    cricket->song += per_s * SIM_DT_S;
    if (cricket->song >= 1) {
        cricket->song = rng_range(&insects->rng, -VARIES_CHIRP, VARIES_CHIRP);
        const Vec3 perch = { at.x, at.y, terrain_height(&sim->terrain, at.x, at.y) + PERCH_M };
        add_chirp(insects, sim, ears, perch, own, song, out);
    }
}

/* The fewer are out, the more squares are empty. Each one that is there rests now and then. */
static bool sings_now(const Sim *sim, int32_t ix, int32_t iy, float out_part) {
    if (hash_unit(ix, iy, ASK_LIVES) >= CRICKETS_PER_SQUARE * out_part) {
        return false;
    }
    const float bouts = (float)sim_time_s(sim) / BOUT_S + hash_unit(ix, iy, ASK_OWN);
    return hash_unit(ix, iy, ASK_BOUT + (uint32_t)bouts) < SINGS;
}

static bool has_grass(const Grass *grass, Vec2 at_m) {
    const GroundCell cell = ground_cell_of(at_m);
    return grass->is_sown && ground_contains(grass->grid, cell.ix, cell.iy) &&
           grass->length_cm[ground_index(grass->grid, cell.ix, cell.iy)] > 0;
}

static void add_chirp(Insects *insects, const Sim *sim, const Ears *ears, Vec3 at, float own,
                      const CricketSong *song, SoundStep *out) {
    SoundStrike *strike = sound_step_add(out);
    if (!strike) {
        return;
    }
    const float temp_c = sim->atmosphere.temp_c;
    const float slower =
        insects_chirps_per_min(SONG_TABLE_C) / fmaxf(insects_chirps_per_min(temp_c), 1);
    const float pulse_s = song->pulse_s * slower;
    const float level = rng_range(&insects->rng, 0.8f, 1.15f) * sound_pascals(song->db);
    *strike = (SoundStrike){
        .is_choir = true,
        .delay_s = rng_range(&insects->rng, 0, SIM_DT_S),
        .rise_s = 0.09f * pulse_s,
        .tone_pa = sqrtf(2) * level,
        .tone_hz = song->hz * (1 + PITCH_PER_C * (temp_c - SONG_TABLE_C)) *
                   (1 + VARIES_SINGER * (2 * own - 1)),
        .hold_s = 0.35f * pulse_s,
        .tone_fade_s = 0.13f * pulse_s,
        .repeats = song->pulses - 1,
        .repeat_s = pulse_s,
        .repeat_gain = song->pulse_gain,
    };
    ears_place(ears, at, strike);
}

static void hear_far_crickets(const Sim *sim, float out_part, SoundBed *out) {
    const float pa = sim->grass.is_sown ? sqrtf(out_part) * sound_pascals(FAR_CRICKETS_DB) : 0;
    *out = (SoundBed){ .pa = { pa, pa },
                       .noise = { 1, 1, SOUND_HZ },
                       .unrest = 0.3f,
                       .unrest_hz = 1.5f,
                       .ring_hz = FAR_CRICKETS_HZ *
                                  (1 + PITCH_PER_C * (sim->atmosphere.temp_c - SONG_TABLE_C)),
                       .ring_width_hz = FAR_CRICKETS_WIDE_HZ };
}

static void hear_cicadas(Insects *insects, const Sim *sim, SoundBed *out) {
    const float keeps = expf(-SIM_DT_S / CICADAS_SWELL_S);
    insects->swell =
        keeps * insects->swell + sqrtf(3 * (1 - keeps * keeps)) * rng_range(&insects->rng, -1, 1);
    const float pa = sqrtf(insects_cicadas_out(sim)) * sound_pascals(CICADAS_DB) *
                     clampf(1 + 0.4f * insects->swell, 0.25f, 2);
    *out = (SoundBed){ .pa = { pa, pa },
                       .noise = { 1, 1, CICADAS_GRAINS_PER_S },
                       .unrest = 0.35f,
                       .unrest_hz = 9,
                       .ring_hz = CICADAS_HZ,
                       .ring_width_hz = CICADAS_WIDE_HZ };
}
