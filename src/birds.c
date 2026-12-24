#include "birds.h"

#define NOTES_MAX 7

/* TASTE: so many begin in a second when all that can sing are at their readiest */
#define BEGIN_PER_S 0.075f
#define DAWN_MORE 3.5f /* the chorus of the dawn, from the first light to an hour after sunrise */
#define DAWN_FROM_RAD (-0.16f)
#define DAWN_TO_RAD 0.16f
#define WINTER_LESS 0.35f
/* the wind at 10 m and the rain that silence them */
#define CALM_MPS 6.0f
#define TOO_WINDY_MPS 11.0f
#define TOO_WET_MM_H 2.0f
/* nearer than this it flies off, farther the faster she goes */
#define SHY_M 5.0f
#define SHY_M_MPS 1.6f
#define VARIES_PITCH 0.05f
#define VARIES_TIME 0.08f

typedef struct {
    float hz, to_hz, held_s;
    float level;   /* against the bird's own */
    float after_s; /* from its start to the next note */
    int32_t repeats;
    float repeat_s, repeat_gain;
} Note;

typedef struct {
    const char *name;
    int32_t from_day, to_day;      /* may pass the new year */
    float from_deg, to_deg;        /* the height of the sun */
    float ready, warm_from_c;      /* how often against the others; and not when it is colder */
    float near_m, far_m, height_m; /* where it sits */
    float db;                      /* at 1 m */
    int32_t songs;                 /* at most, one after the other */
    float pause_s;
    int32_t notes;
    Note note[NOTES_MAX];
} Singer;

/* What lives on such an island in Japan. Seasons, hours, pitches and rhythms are from memory of
 * the birds, no recording was measured. TASTE, and levels some 15 dB below those of real ones. */
/* clang-format off */
static const Singer SINGERS[] = {
    { "bush warbler", 40, 235, -5, 60, 1.0f, -20, 18, 55, 3, 68, 5, 7.0f, 4, {
        { 1650, 1680, 0.80f, 0.7f, 0.97f, 0, 0, 0 },  /* hooo ... */
        { 2300, 3300, 0.06f, 1.0f, 0.13f, 0, 0, 0 },  /* ho */
        { 3900, 2700, 0.10f, 1.1f, 0.16f, 0, 0, 0 },  /* ke */
        { 2500, 1900, 0.17f, 0.9f, 0.40f, 0, 0, 0 } } }, /* kyo */
    { "lesser cuckoo", 135, 215, -90, 40, 0.5f, -20, 25, 60, 12, 67, 6, 2.6f, 6, {
        { 1500, 1900, 0.07f, 0.8f, 0.17f, 0, 0, 0 },
        { 2100, 2300, 0.08f, 1.0f, 0.19f, 0, 0, 0 },
        { 2500, 1900, 0.10f, 1.1f, 0.27f, 0, 0, 0 },
        { 1900, 1700, 0.07f, 0.9f, 0.15f, 0, 0, 0 },
        { 1800, 1600, 0.07f, 0.8f, 0.15f, 0, 0, 0 },
        { 1700, 1400, 0.09f, 0.7f, 0.40f, 0, 0, 0 } } },
    { "turtle dove", 1, 365, -4, 90, 0.5f, -20, 20, 50, 6, 65, 5, 0.75f, 4, {
        { 560, 610, 0.13f, 0.7f, 0.27f, 0, 0, 0 },
        { 570, 620, 0.13f, 0.8f, 0.36f, 0, 0, 0 },
        { 540, 510, 0.27f, 1.0f, 0.46f, 0, 0, 0 },
        { 530, 500, 0.27f, 0.9f, 0.50f, 0, 0, 0 } } },
    { "great tit", 25, 200, -4, 90, 0.9f, -20, 14, 40, 5, 62, 7, 1.6f, 2, {
        { 6100, 5700, 0.05f, 0.8f, 0.24f, 1, 0.11f, 1.0f },
        { 4300, 4100, 0.17f, 1.0f, 0.35f, 0, 0, 0 } } },
    { "sparrow", 1, 365, -3, 90, 1.0f, -20, 10, 30, 3, 58, 9, 0.55f, 1, {
        { 5200, 3300, 0.045f, 1.0f, 0.12f, 0, 0, 0 } } },
    { "bulbul", 250, 80, -2, 90, 0.8f, -20, 15, 45, 7, 65, 3, 2.2f, 2, {
        { 2700, 3700, 0.12f, 0.9f, 0.20f, 0, 0, 0 },
        { 3700, 2600, 0.24f, 1.0f, 0.45f, 0, 0, 0 } } },
    { "kite", 1, 365, 12, 90, 0.35f, -20, 50, 110, 45, 78, 2, 9.0f, 2, {
        { 3000, 2700, 0.65f, 0.8f, 0.80f, 0, 0, 0 },     /* piii */
        { 2900, 2350, 0.07f, 1.0f, 1.60f, 9, 0.11f, 0.93f } } }, /* hyororororo */
    { "owl", 1, 365, -90, -8, 0.35f, -20, 45, 90, 8, 72, 3, 14.0f, 5, {
        { 410, 390, 0.28f, 1.0f, 0.62f, 0, 0, 0 },
        { 405, 385, 0.30f, 0.9f, 2.90f, 0, 0, 0 },
        { 430, 420, 0.08f, 0.6f, 0.24f, 1, 0.13f, 1.0f },
        { 440, 420, 0.13f, 0.8f, 0.42f, 0, 0, 0 },
        { 420, 370, 0.42f, 1.0f, 0.60f, 0, 0, 0 } } },
    { "nightjar", 125, 235, -90, -6, 0.5f, 12, 35, 80, 2, 66, 4, 2.4f, 1, {
        { 1500, 1050, 0.040f, 1.0f, 4.20f, 17, 0.215f, 1.0f } } },
    { "evening cicada", 180, 250, -7, 7, 1.3f, 20, 15, 45, 5, 60, 4, 6.0f, 2, {
        { 4100, 4250, 0.075f, 0.8f, 1.05f, 7, 0.13f, 1.04f },  /* kana kana kana, ... */
        { 4200, 4050, 0.080f, 1.0f, 2.30f, 11, 0.17f, 0.90f } } }, /* slower and fading */
    { "min-min cicada", 195, 255, 15, 80, 0.7f, 24, 15, 40, 5, 56, 5, 1.2f, 3, {
        { 4300, 4700, 0.55f, 0.7f, 0.62f, 0, 0, 0 },
        { 4700, 4500, 0.19f, 1.0f, 1.62f, 5, 0.27f, 1.02f },
        { 4600, 4150, 1.20f, 0.9f, 1.50f, 0, 0, 0 } } },
};
/* clang-format on */
#define SINGER_COUNT ((int32_t)(sizeof SINGERS / sizeof SINGERS[0]))

static float fair_enough(const Sim *sim);
static float sun_height_rad(const Sim *sim);
static bool is_season(const Singer *singer, int32_t day);
static void maybe_one_more(Birds *birds, const Sim *sim, const Ears *ears, float fair);
static Bird bird_of(Birds *birds, const Sim *sim, const Ears *ears, int32_t kind);
static bool is_scared(const Bird *bird, const Sim *sim, const Ears *ears);
static void sing_note(Birds *birds, Bird *bird, const Ears *ears, SoundStep *out);
static float varied(Birds *birds, float by);

void birds_init(Birds *birds, uint32_t seed) {
    *birds = (Birds){ 0 };
    rng_seed(&birds->rng, seed);
}

void birds_hear(Birds *birds, const Sim *sim, const Ears *ears, SoundStep *out) {
    const float fair = fair_enough(sim);
    maybe_one_more(birds, sim, ears, fair);
    for (int32_t i = 0; i < BIRDS_AT_ONCE; i++) {
        Bird *bird = &birds->birds[i];
        if (bird->songs_left == 0) {
            continue;
        }
        if (fair <= 0 || is_scared(bird, sim, ears)) {
            bird->songs_left = 0;
            continue;
        }
        bird->next_in_s -= SIM_DT_S;
        if (bird->next_in_s <= 0) {
            sing_note(birds, bird, ears, out);
        }
    }
}

int32_t birds_kinds(void) {
    return SINGER_COUNT;
}

const char *birds_name(int32_t kind) {
    return SINGERS[kind].name;
}

float birds_readiness(const Sim *sim, int32_t kind) {
    const Singer *singer = &SINGERS[kind];
    const float sun_deg = sun_height_rad(sim) * (180 / PI_F);
    if (!is_season(singer, sim->clock.day_of_year) || sun_deg < singer->from_deg ||
        sun_deg > singer->to_deg || sim->atmosphere.temp_c < singer->warm_from_c) {
        return 0;
    }
    return singer->ready;
}

static float fair_enough(const Sim *sim) {
    const float wind_mps = vec2_len(sim->wind.mean_mps);
    return clampf((TOO_WINDY_MPS - wind_mps) / (TOO_WINDY_MPS - CALM_MPS), 0, 1) *
           clampf(1 - sim->atmosphere.rain_rate_mm_h / TOO_WET_MM_H, 0, 1);
}

static float sun_height_rad(const Sim *sim) {
    return asinf(clampf(sim->sky.sun_dir.z, -1, 1));
}

static bool is_season(const Singer *singer, int32_t day) {
    const bool since = day >= singer->from_day, until = day <= singer->to_day;
    return singer->from_day <= singer->to_day ? since && until : since || until;
}

static void maybe_one_more(Birds *birds, const Sim *sim, const Ears *ears, float fair) {
    float ready = 0;
    for (int32_t kind = 0; kind < SINGER_COUNT; kind++) {
        ready += birds_readiness(sim, kind);
    }
    const float sun_rad = sun_height_rad(sim);
    const bool is_dawn =
        sun_rad > DAWN_FROM_RAD && sun_rad < DAWN_TO_RAD && sim->clock.day_s < CLOCK_NOON_S;
    const float often = BEGIN_PER_S * fminf(ready, 1.5f) * fair * (is_dawn ? DAWN_MORE : 1) *
                        (clock_season(&sim->clock) == SEASON_WINTER ? WINTER_LESS : 1);
    if (rng_unit(&birds->rng) >= often * SIM_DT_S) {
        return;
    }
    float left = rng_unit(&birds->rng) * ready;
    int32_t kind = -1;
    while (left >= 0 && kind < SINGER_COUNT - 1) {
        left -= birds_readiness(sim, ++kind);
    }
    for (int32_t i = 0; i < BIRDS_AT_ONCE; i++) {
        if (birds->birds[i].songs_left == 0) {
            birds->birds[i] = bird_of(birds, sim, ears, kind);
            return;
        }
    }
}

static Bird bird_of(Birds *birds, const Sim *sim, const Ears *ears, int32_t kind) {
    const Singer *singer = &SINGERS[kind];
    const float turn = rng_range(&birds->rng, 0, TAU_F);
    const float far_m = rng_range(&birds->rng, singer->near_m, singer->far_m);
    Vec3 at = { ears->at.x + far_m * cosf(turn), ears->at.y + far_m * sinf(turn), 0 };
    at.z = terrain_height(&sim->terrain, at.x, at.y) + singer->height_m;
    return (Bird){
        .songs_left = 1 + (int32_t)rng_range(&birds->rng, 0, (float)singer->songs),
        .kind = kind,
        .at = at,
        .pitch = varied(birds, VARIES_PITCH),
        .haste = varied(birds, VARIES_TIME),
        .loudness = varied(birds, 0.3f) * sound_pascals(singer->db),
    };
}

static bool is_scared(const Bird *bird, const Sim *sim, const Ears *ears) {
    const float shy_m = SHY_M + SHY_M_MPS * vec3_len(sim_hero_motion(sim).vel);
    return vec3_len(vec3_sub(bird->at, ears->at)) < shy_m;
}

static void sing_note(Birds *birds, Bird *bird, const Ears *ears, SoundStep *out) {
    const Singer *singer = &SINGERS[bird->kind];
    const Note *note = &singer->note[bird->note];
    SoundStrike *strike = sound_step_add(out);
    if (strike) {
        const float hz = note->hz * bird->pitch * varied(birds, 0.01f);
        *strike = (SoundStrike){
            .is_choir = true,
            .rise_s = 0.12f * note->held_s + 0.003f,
            .tone_pa = sqrtf(2) * bird->loudness * note->level * varied(birds, 0.1f),
            .tone_hz = hz,
            .tone_to_hz = hz * note->to_hz / note->hz,
            .hold_s = note->held_s * bird->haste,
            .tone_fade_s = 0.05f * note->held_s + 0.006f,
            .repeats = note->repeats,
            .repeat_s = note->repeat_s * bird->haste,
            .repeat_gain = note->repeat_gain,
        };
        ears_place(ears, bird->at, strike);
    }
    /* a whole time to the next, not from the step it was noticed in */
    bird->next_in_s += note->after_s * bird->haste * varied(birds, 0.02f);
    bird->note++;
    if (bird->note == singer->notes) {
        bird->note = 0;
        bird->songs_left--;
        bird->next_in_s += singer->pause_s * varied(birds, 0.35f);
    }
}

static float varied(Birds *birds, float by) {
    return 1 + rng_range(&birds->rng, -by, by);
}
