/* sound: the mixer, sample by sample, without a sound card. */
#include "check.h"

#include <math.h>
#include <string.h>

#include "sound.h"
#include "vec.h"

#define SEED 11u
#define FULL_PA 0.15f /* what the mixer makes a full sample of */
#define BLOCK 480     /* frames */
#define SECOND SOUND_HZ
#define WAY_TOO_LOUD_PA 50.0f
/* what noise that is cut off at once leaps by, against the largest step it takes by itself */
#define MOST_JUMP 1.2f

typedef struct {
    float peak, rms, jump;
    int32_t crossings;
} Heard;

static Sound sound; /* 40 kB: not on the stack */
static float last;  /* sample of the left ear */

static void start_silent(void);
static SoundStep low_noise(float pa);
static SoundStep one_tone(float hz, float pa);
static Heard listen(int32_t frames);

TEST(silence_in_is_silence_out) {
    start_silent();
    const SoundStep nothing = { .loudness = 1 };
    CHECK(sound_post(&sound, &nothing));
    CHECK_NEAR(listen(SECOND).peak, 0, 0.0);
}

TEST(nothing_is_heard_at_loudness_0) {
    start_silent();
    SoundStep step = low_noise(1);
    step.loudness = 0;
    CHECK(sound_post(&sound, &step));
    CHECK_NEAR(listen(SECOND).peak, 0, 0.0);
}

TEST(far_too_loud_stays_within_a_full_sample) {
    start_silent();
    SoundStep step = low_noise(WAY_TOO_LOUD_PA);
    SoundStrike *strike;
    while ((strike = sound_step_add(&step))) {
        *strike = one_tone(200, WAY_TOO_LOUD_PA).strikes[0];
    }
    CHECK(sound_post(&sound, &step));
    const Heard heard = listen(SECOND);
    CHECK(heard.peak <= 1);
    CHECK(heard.peak > 0.9f);
}

TEST(peak_stays_under_the_volume) {
    start_silent();
    SoundStep step = low_noise(WAY_TOO_LOUD_PA);
    step.loudness = 0.5f;
    CHECK(sound_post(&sound, &step));
    CHECK(listen(SECOND).peak <= 0.5f);
}

TEST(bed_has_the_pressure_that_was_asked_for) {
    static const SoundNoise NOISES[] = { { 35, 300, SOUND_HZ },
                                         { 1500, 7000, SOUND_HZ },
                                         { 1500, 7000, 3000 } };
    for (int32_t i = 0; i < 3; i++) {
        start_silent();
        SoundStep step = low_noise(0.1f * FULL_PA);
        step.bed[SOUND_BED_WIND].noise = NOISES[i];
        CHECK(sound_post(&sound, &step));
        listen(SECOND);
        CHECK_REL(listen(4 * SECOND).rms, 0.1f, 0.15);
    }
}

TEST(wind_that_stops_or_starts_at_once_does_not_click) {
    start_silent();
    const SoundStep loud = low_noise(0.3f * FULL_PA), none = low_noise(0);
    CHECK(sound_post(&sound, &loud));
    listen(SECOND / 2);
    const float by_itself = listen(4 * SECOND).jump;
    SoundStep hushed = loud;
    hushed.loudness = 0;
    const SoundStep *posts[] = { &none, &loud, &hushed, &loud, &none, &loud, &hushed };
    for (int32_t i = 0; i < 7; i++) {
        CHECK(sound_post(&sound, posts[i]));
        CHECK(listen(SECOND / 2).jump < MOST_JUMP * by_itself);
    }
}

/* a sine of this height moves by at most height * tau * f / rate from one sample to the next */
TEST(strike_begins_and_ends_without_a_click) {
    start_silent();
    const SoundStep nothing = { .loudness = 1 }; /* the fade from 0 would hide it */
    CHECK(sound_post(&sound, &nothing));
    listen(SECOND);
    const SoundStep step = one_tone(100, 0.5f * FULL_PA);
    CHECK(sound_post(&sound, &step));
    const float steepest = 0.5f * TAU_F * 100 / SOUND_HZ;
    CHECK(listen(SECOND).jump < 1.05f * steepest);
}

TEST(tone_has_its_pitch) {
    start_silent();
    SoundStep step = one_tone(1000, 0.5f * FULL_PA);
    step.strikes[0].tone_fade_s = 10;
    CHECK(sound_post(&sound, &step));
    CHECK_NEAR(listen(SECOND).crossings, 2000, 2);
}

TEST(higher_corners_sound_higher) {
    start_silent();
    SoundStep step = low_noise(0.1f * FULL_PA);
    CHECK(sound_post(&sound, &step));
    const int32_t low = listen(SECOND).crossings;
    step.bed[SOUND_BED_WIND].noise = (SoundNoise){ 3000, 8000, SOUND_HZ };
    CHECK(sound_post(&sound, &step));
    listen(SECOND);
    CHECK(listen(SECOND).crossings > 4 * low);
}

TEST(delayed_strike_waits_that_long) {
    start_silent();
    SoundStep step = one_tone(1000, 0.5f * FULL_PA);
    step.strikes[0].delay_s = 0.1f;
    CHECK(sound_post(&sound, &step));
    CHECK_NEAR(listen(SECOND / 10).peak, 0, 0.0);
    CHECK(listen(SECOND / 100).peak > 0.1f);
}

TEST(strike_too_many_is_dropped_and_counted) {
    start_silent();
    SoundStep step = one_tone(100, 0.01f * FULL_PA);
    while (step.strike_count < SOUND_STEP_STRIKES) {
        step.strikes[step.strike_count++] = step.strikes[0];
    }
    CHECK(sound_step_add(&step) == NULL);
    const int32_t posts = SOUND_VOICES / SOUND_STEP_STRIKES;
    for (int32_t i = 0; i < posts; i++) {
        CHECK(sound_post(&sound, &step));
    }
    listen(1);
    CHECK_INT(sound.dropped_strikes, 0);
    CHECK(sound_post(&sound, &step));
    listen(1);
    CHECK_INT(sound.dropped_strikes, SOUND_STEP_STRIKES);
    listen(SECOND); /* they are over: there is room again */
    CHECK(sound_post(&sound, &step));
    listen(1);
    CHECK_INT(sound.dropped_strikes, SOUND_STEP_STRIKES);
}

TEST(post_is_refused_while_nobody_mixes) {
    start_silent();
    const SoundStep step = low_noise(0.01f);
    for (uint32_t i = 0; i < SOUND_QUEUE_STEPS; i++) {
        CHECK(sound_post(&sound, &step));
    }
    CHECK(!sound_post(&sound, &step));
    listen(1);
    CHECK(sound_post(&sound, &step));
}

TEST(samples_do_not_depend_on_how_the_card_asks_for_them) {
    static float whole[2 * SECOND], parts[2 * SECOND];
    SoundStep step = one_tone(300, 0.3f * FULL_PA);
    step.bed[SOUND_BED_WIND] = low_noise(0.1f * FULL_PA).bed[SOUND_BED_WIND];
    start_silent();
    CHECK(sound_post(&sound, &step));
    sound_mix(&sound, whole, SECOND);
    start_silent();
    CHECK(sound_post(&sound, &step));
    for (int32_t at = 0, n = 1; at < SECOND; at += n, n = n % 700 + 37) {
        n = at + n < SECOND ? n : SECOND - at;
        sound_mix(&sound, parts + 2 * at, n);
    }
    CHECK(memcmp(whole, parts, sizeof whole) == 0);
}

static void start_silent(void) {
    sound_init(&sound, SEED);
    last = 0;
}

static SoundStep low_noise(float pa) {
    SoundStep step = { .loudness = 1 };
    step.bed[SOUND_BED_WIND] = (SoundBed){ .pa = { pa, pa }, .noise = { 5, 20, SOUND_HZ } };
    return step;
}

static SoundStep one_tone(float hz, float pa) {
    SoundStep step = { .loudness = 1, .strike_count = 1 };
    step.strikes[0] =
        (SoundStrike){ .tone_pa = pa, .tone_hz = hz, .tone_fade_s = 0.05f, .gain = { 1, 1 } };
    return step;
}

/* the next samples of the left ear; jumps count from the sample before them */
static Heard listen(int32_t frames) {
    Heard heard = { 0 };
    double sum = 0;
    for (int32_t at = 0; at < frames; at += BLOCK) {
        float stereo[2 * BLOCK];
        const int32_t count = frames - at < BLOCK ? frames - at : BLOCK;
        sound_mix(&sound, stereo, count);
        for (int32_t i = 0; i < count; i++) {
            const float sample = stereo[2 * i];
            heard.peak = fmaxf(heard.peak, fabsf(sample));
            heard.jump = fmaxf(heard.jump, fabsf(sample - last));
            heard.crossings += (sample > 0) != (last > 0);
            sum += (double)sample * (double)sample;
            last = sample;
        }
    }
    heard.rms = (float)sqrt(sum / frames);
    return heard;
}
