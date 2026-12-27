#include "fight_sounds.h"

#include <string.h>

#include "hero_sword.h"
#include "struck.h"

/* the tables below hold for these blows; in her fight steel meets with 5 to 50, bodies with 0.2 to
 * 30, the ground with up to 10 (measured) */
#define STEEL_NS 16.0f
#define BODY_NS 9.0f
#define WOOD_NS 3.0f
#define GROUND_NS 5.0f
#define FAINTEST 0.03f
#define APART_STEPS 4 /* so long until the same pair sounds as a new blow */
#define SLIDES_EVERY 2
#define SLIDES_HARDEST 1.5f
#define SLIDES_STEEL 0.6f
#define SLIDES_ELSE 0.3f
#define RINGS_IN_GROUND 0.4f
#define SLIDES_FROM_MPS 0.4f
#define SLIDES_AT_MPS 4.0f
#define MODES 5
#define RING_LEAST_S 0.10f
#define RING_MOST_S 0.55f
#define RING_GROUND_S 0.12f
#define FLASH_LANDS_S 0.045f /* the second crack is heard as one of its own */

/* The lowest bending tones of a katana held in two hands (as in sword_sounds.c) and one more. They
 * are no multiples of each other, and two blades of unlike length make them beat. The rest is
 * TASTE, set by numbers and by nobody's ear yet. */
static const float MODE_HZ[MODES] = { 697, 1366, 2258, 3373, 5010 };
static const float MODE_DB[MODES] = { 47, 51, 52, 50, 46 };
/* clang-format off */
static const StruckSound
    CLASH   = {   0, 0.010f,  0, 0.000f, 0.007f, 72, { 1800, 12000, 48000 } },
    SCRAPE  = {   0, 0.010f,  0, 0.006f, 0.030f, 58, { 2200,  8500, 20000 } },
    THUD    = {  82, 0.055f, 69, 0.002f, 0.030f, 70, {   80,   900, 48000 } },
    TEAR    = {   0, 0.010f,  0, 0.008f, 0.075f, 60, {  700,  5200, 16000 } },
    KNOCK   = { 420, 0.018f, 63, 0.000f, 0.012f, 63, {  400,  3600, 48000 } },
    STRAW   = {   0, 0.010f,  0, 0.003f, 0.060f, 53, { 1200,  7000,  4000 } },
    EARTH   = { 140, 0.020f, 60, 0.001f, 0.018f, 66, {  200,  2600, 30000 } },
    SLAP    = {   0, 0.010f,  0, 0.001f, 0.014f, 72, {  250,  1900, 48000 } },
    SKIN    = {   0, 0.010f,  0, 0.012f, 0.032f, 56, {  350,  2400, 14000 } },
    TAP     = {   0, 0.010f,  0, 0.000f, 0.006f, 78, { 1000,  4200, 48000 } },
    HUM     = {  96, 0.030f, 62, 0.003f, 0.010f,  0, {   60,   300, 48000 } },
    GUST    = {   0, 0.010f,  0, 0.160f, 0.420f, 66, {  140,  1500, 12000 } },
    CRACKS  = {   0, 0.010f,  0, 0.000f, 0.014f, 95, { 1100, 14000, 48000 } },
    BOOMS   = {  62, 0.070f, 86, 0.001f, 0.050f, 74, {   60,   500, 48000 } },
    RUSHES  = {   0, 0.010f,  0, 0.020f, 0.170f, 79, {  350,  4200, 30000 } },
    PRESSES = {  44, 0.420f, 68, 0.060f, 0.300f, 59, {   20,   110, 48000 } };
/* clang-format on */

static void clash(FightSounds *sounds, const Fight *fight, const FightEvent *event,
                  const Ears *ears, SoundStep *out);
static void ring(FightSounds *sounds, const Fighter *whose, Vec3 at, float hard, float ring_s,
                 int32_t modes, const Ears *ears, SoundStep *out);
static SoundStrike *add(FightSounds *sounds, const StruckSound *sound, float hard, Vec3 at,
                        const Ears *ears, SoundStep *out);

static void slide(FightSounds *sounds, const FightEvent *event, const Ears *ears, SoundStep *out);
static void blow(FightSounds *sounds, const Fight *fight, const FightEvent *event, const Ears *ears,
                 SoundStep *out);

void fight_sounds_init(FightSounds *sounds, uint32_t seed) {
    memset(sounds, 0, sizeof *sounds);
    memset(sounds->since, UINT8_MAX, sizeof sounds->since);
    rng_seed(&sounds->rng, seed);
}

void fight_sounds_hear(FightSounds *sounds, const Fight *fight, const Ears *ears, SoundStep *out) {
    for (size_t i = 0; i < sizeof sounds->since; i++) {
        uint8_t *since = (uint8_t *)sounds->since + i;
        *since += *since < UINT8_MAX;
    }
    for (int32_t i = 0; i < fight->event_count; i++) {
        const FightEvent *event = &fight->event[i];
        uint8_t *since = &sounds->since[event->with][event->who][event->whom];
        if (event->is_new && *since >= APART_STEPS) {
            blow(sounds, fight, event, ears, out);
            *since = 0;
        } else if (event->slide_mps > SLIDES_FROM_MPS && *since >= SLIDES_EVERY) {
            slide(sounds, event, ears, out); /* they stay together */
            *since = 0;
        }
    }
}

static float slides_hard(const FightEvent *event) {
    return fminf(event->slide_mps / SLIDES_AT_MPS, SLIDES_HARDEST);
}

static void slide(FightSounds *sounds, const FightEvent *event, const Ears *ears, SoundStep *out) {
    const bool is_steel = event->with == MEETS_STEEL;
    const StruckSound *sound = is_steel ? &SCRAPE : event->with == MEETS_FINGERS ? &SKIN : &TEAR;
    add(sounds, sound, slides_hard(event) * (is_steel ? SLIDES_STEEL : SLIDES_ELSE), event->at,
        ears, out);
}

static void blow(FightSounds *sounds, const Fight *fight, const FightEvent *event, const Ears *ears,
                 SoundStep *out) {
    const float slides = slides_hard(event);
    switch (event->with) {
    case MEETS_STEEL: clash(sounds, fight, event, ears, out); break;
    case MEETS_BODY:
        add(sounds, &THUD, event->impulse_ns / BODY_NS, event->at, ears, out);
        add(sounds, &TEAR, slides, event->at, ears, out);
        break;
    case MEETS_WOOD:
        add(sounds, &KNOCK, event->impulse_ns / WOOD_NS, event->at, ears, out);
        add(sounds, &STRAW, slides, event->at, ears, out);
        break;
    case MEETS_GROUND:
        add(sounds, &EARTH, event->impulse_ns / GROUND_NS, event->at, ears, out);
        ring(sounds, &fight->all[event->who], event->at,
             RINGS_IN_GROUND * event->impulse_ns / GROUND_NS, RING_GROUND_S, 3, ears, out);
        break;
    case MEETS_FINGERS:
        fight_sounds_fingers(sounds, event->at, event->impulse_ns / STEEL_NS, ears, out);
        break;
    }
}

/* Harder is brighter and longer: more of the high tones, and the hands hold less of it back. */
static void clash(FightSounds *sounds, const Fight *fight, const FightEvent *event,
                  const Ears *ears, SoundStep *out) {
    const float hard = event->impulse_ns / STEEL_NS;
    const float ring_s = lerpf(RING_LEAST_S, RING_MOST_S, clampf(hard, 0, 1));
    const int32_t modes = hard > 0.5f ? MODES : 3;
    add(sounds, &CLASH, hard, event->at, ears, out);
    ring(sounds, &fight->all[event->who], event->at, hard, ring_s, modes, ears, out);
    ring(sounds, &fight->all[event->whom], event->at, 0.7f * hard, ring_s, modes, ears, out);
}

/* a bar half as long bends four times as fast */
static void ring(FightSounds *sounds, const Fighter *whose, Vec3 at, float hard, float ring_s,
                 int32_t modes, const Ears *ears, SoundStep *out) {
    const float shorter = BLADE_M / fmaxf(whose->make.blade_m, 0.2f);
    /* taste: by the length, not its square, or a short sword squeaks */
    for (int32_t i = 0; i < modes; i++) {
        const float hz = MODE_HZ[i] * shorter;
        SoundStrike *tone =
            add(sounds,
                &(StruckSound){ .tone_hz = hz,
                                .tone_fade_s = ring_s * sqrtf(MODE_HZ[0] / MODE_HZ[i]),
                                .tone_db = MODE_DB[i] },
                hard, at, ears, out);
        if (tone) {
            tone->tone_hz = hz; /* it is always the same blade */
        }
    }
}

void fight_sounds_earth(FightSounds *sounds, Vec3 at, float hard, const Ears *ears,
                        SoundStep *out) {
    add(sounds, &EARTH, hard, at, ears, out);
}

void fight_sounds_leap(FightSounds *sounds, Vec3 at, const Ears *ears, SoundStep *out) {
    add(sounds, &GUST, 1, at, ears, out);
}

void fight_sounds_flash(FightSounds *sounds, Vec3 from, Vec3 to, const Ears *ears,
                        SoundStep *out) {
    add(sounds, &CRACKS, 1, from, ears, out);
    add(sounds, &BOOMS, 1, from, ears, out);
    add(sounds, &RUSHES, 1, vec3_lerp(from, to, 0.5f), ears, out);
    SoundStrike *lands = add(sounds, &CRACKS, 0.5f, to, ears, out);
    if (lands) {
        lands->delay_s += FLASH_LANDS_S;
    }
}

void fight_sounds_fingers(FightSounds *sounds, Vec3 at, float hard, const Ears *ears,
                          SoundStep *out) {
    add(sounds, &TAP, hard, at, ears, out);
    add(sounds, &SLAP, hard, at, ears, out);
    add(sounds, &SKIN, hard, at, ears, out);
    add(sounds, &HUM, hard, at, ears, out);
}

void fight_sounds_power(FightSounds *sounds, Vec3 at, float hard, const Ears *ears,
                        SoundStep *out) {
    SoundStrike *strike = add(sounds, &PRESSES, hard, at, ears, out);
    if (strike) {
        strike->hold_s = 0.15f;
        strike->tone_to_hz = 0.75f * strike->tone_hz;
    }
}

static SoundStrike *add(FightSounds *sounds, const StruckSound *sound, float hard, Vec3 at,
                        const Ears *ears, SoundStep *out) {
    if (hard < FAINTEST) {
        return NULL;
    }
    SoundStrike *strike = sound_step_add(out);
    if (strike) {
        *strike = struck(&sounds->rng, sound, fminf(hard, 2));
        ears_place(ears, at, strike);
    }
    return strike;
}
