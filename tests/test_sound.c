/* sound: the mixer, sample by sample, without a sound card. */
#include "check.h"

#include <math.h>
#include <pthread.h>
#include <string.h>

#include "sound.h"
#include "vec.h"

#define SEED 11u
#define FULL_PA 0.15f /* what the mixer makes a full sample of */
#define BLOCK 480     /* frames */
#define SECOND SOUND_HZ
#define THREAD_POSTS 100000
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
static void *post_numbers(void *unused);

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
    CHECK(sound.voice[0].heard_pa > 0.4f * FULL_PA); /* others know how loud it will be */
    CHECK(listen(SECOND / 100).peak > 0.1f);
}

/* the weakest of them, and it does not click: every tone here is slow */
TEST(strike_too_many_takes_the_place_of_the_weakest) {
    start_silent();
    const SoundStep nothing = { .loudness = 1 };
    CHECK(sound_post(&sound, &nothing));
    listen(SECOND);
    for (int32_t i = 0; i < SOUND_VOICES; i++) {
        SoundStep step = one_tone(50, i == 7 ? 0.001f : 0.002f);
        step.strikes[0].tone_fade_s = 10;
        CHECK(sound_post(&sound, &step));
        listen(1);
    }
    listen(SOUND_HZ / 200); /* a quarter of a turn: the weakest is at its height */
    CHECK_INT(sound.cut_voices, 0);
    const SoundStep late = one_tone(50, 0.0004f);
    CHECK(sound_post(&sound, &late));
    const float steepest = SOUND_VOICES * 0.002f / FULL_PA * TAU_F * 50 / SOUND_HZ;
    CHECK(listen(SECOND / 100).jump < 1.2f * steepest);
    CHECK_INT(sound.cut_voices, 1);
    CHECK_NEAR(sound.voice[7].heard_pa, 0.0004f, 0.0002);
    CHECK_NEAR(sound.cut[0], 0, 1e-4); /* nothing of it is left */
}

TEST(voice_ends_when_nobody_can_hear_it) {
    start_silent();
    SoundStep step = one_tone(100, 0.5f * FULL_PA); /* 1e-4 Pa after 6.6 times its fade */
    CHECK(sound_post(&sound, &step));
    listen(SECOND / 4);
    CHECK(sound.voice[0].active);
    listen(SECOND / 8);
    CHECK(!sound.voice[0].active);
    step.strikes[0].gain = (SoundSides){ 0.01f, 0.01f }; /* far away: sooner */
    CHECK(sound_post(&sound, &step));
    listen(SECOND / 5);
    CHECK(!sound.voice[0].active);
}

TEST(strike_on_one_side_is_silent_on_the_other) {
    start_silent();
    SoundStep step = one_tone(500, 0.5f * FULL_PA);
    step.strikes[0].gain = (SoundSides){ 0, 1 };
    float stereo[2 * BLOCK], left = 0, right = 0;
    CHECK(sound_post(&sound, &step));
    sound_mix(&sound, stereo, BLOCK);
    for (int32_t i = 0; i < BLOCK; i++) {
        left = fmaxf(left, fabsf(stereo[2 * i]));
        right = fmaxf(right, fabsf(stereo[2 * i + 1]));
    }
    CHECK_NEAR(left, 0, 0.0);
    CHECK(right > 0.02f); /* it still fades in */
}

/* 20 dB at ten times the corner */
TEST(air_takes_what_is_high) {
    float peak[2];
    for (int32_t i = 0; i < 2; i++) {
        start_silent();
        SoundStep step = one_tone(5000, 0.5f * FULL_PA);
        step.strikes[0].air_hz = i == 0 ? 0 : 500;
        CHECK(sound_post(&sound, &step));
        peak[i] = listen(SECOND / 4).peak;
    }
    CHECK_REL(peak[0] / peak[1], 10, 0.4);
}

TEST(restless_bed_swells_and_falls) {
    float spread[2];
    for (int32_t i = 0; i < 2; i++) {
        start_silent();
        SoundStep step = low_noise(0.1f * FULL_PA);
        step.bed[SOUND_BED_WIND].noise = (SoundNoise){ 1000, 8000, SOUND_HZ };
        step.bed[SOUND_BED_WIND].unrest = i == 0 ? 0 : 0.5f;
        step.bed[SOUND_BED_WIND].unrest_hz = 1;
        CHECK(sound_post(&sound, &step));
        listen(SECOND);
        float least = 1, most = 0;
        for (int32_t k = 0; k < 40; k++) {
            const float rms = listen(SECOND / 10).rms;
            least = fminf(least, rms);
            most = fmaxf(most, rms);
        }
        spread[i] = most / least;
    }
    CHECK(spread[0] < 1.3f);
    CHECK(spread[1] > 2);
}

TEST(held_tone_glides_to_its_second_pitch_and_then_dies_away) {
    start_silent();
    SoundStep step = one_tone(1000, 0.5f * FULL_PA);
    step.strikes[0].hold_s = 1;
    step.strikes[0].tone_to_hz = 2000;
    CHECK(sound_post(&sound, &step));
    listen(SECOND / 2);
    const Heard middle = listen(SECOND / 10), late = listen(3 * SECOND / 10);
    CHECK_NEAR(middle.crossings, 2 * 0.1 * 1550, 6); /* the mean of 1500 and 1600 Hz */
    CHECK_NEAR(late.crossings, 2 * 0.3 * 1750, 12);
    CHECK_REL(late.peak, 0.5f, 0.03); /* as loud as it began */
    listen(SECOND / 5);               /* held for 0.1 s more, then twice its fade */
    CHECK(listen(SECOND / 10).peak < 0.1f);
}

TEST(repeats_come_in_time_each_with_its_part_of_the_one_before) {
    start_silent();
    SoundStep step = one_tone(1000, 0.4f * FULL_PA);
    step.strikes[0].tone_fade_s = 0.005f;
    step.strikes[0].delay_s = 0.5f; /* the fade from 0 is over */
    step.strikes[0].repeats = 3;
    step.strikes[0].repeat_s = 0.1f;
    step.strikes[0].repeat_gain = 0.5f;
    CHECK(sound_post(&sound, &step));
    listen(SECOND / 2);
    float before = 0;
    for (int32_t i = 0; i < 4; i++) {
        const float peak = listen(SECOND / 20).peak;
        CHECK(i == 0 || fabsf(peak / before - 0.5f) < 0.03f);
        CHECK(peak > 0.03f);
        CHECK(listen(SECOND / 20).peak < 0.01f * peak); /* the gap */
        before = peak;
    }
    CHECK_NEAR(listen(SECOND / 5).peak, 0, 0.0); /* and no fifth */
}

TEST(bed_that_rings_has_its_pitch_and_the_pressure_that_was_asked_for) {
    static const float GRAINS_PER_S[] = { SOUND_HZ, 2000 };
    for (int32_t i = 0; i < 2; i++) {
        start_silent();
        SoundStep step = { .loudness = 1 };
        step.bed[SOUND_BED_CRICKETS] = (SoundBed){ .pa = { 0.1f * FULL_PA, 0 },
                                                   .noise = { 1, 1, GRAINS_PER_S[i] },
                                                   .ring_hz = 4000,
                                                   .ring_width_hz = 300 };
        CHECK(sound_post(&sound, &step));
        listen(SECOND);
        const Heard heard = listen(4 * SECOND);
        CHECK_REL(heard.rms, 0.1f, 0.1);
        CHECK_REL(heard.crossings, 4.0 * 2 * 4000, 0.03);
    }
}

TEST(choir_never_takes_a_voice_from_a_step) {
    start_silent();
    SoundStep step = one_tone(100, 0.001f);
    step.strikes[0].tone_fade_s = 10;
    CHECK(sound_post(&sound, &step));
    step = one_tone(3000, 0.01f); /* all of them louder than that one */
    step.strikes[0].is_choir = true;
    step.strikes[0].tone_fade_s = 10;
    for (int32_t i = 0; i < SOUND_VOICES + SOUND_CHOIR_VOICES; i++) {
        CHECK(sound_post(&sound, &step));
        listen(1);
    }
    CHECK_INT(sound.cut_voices, SOUND_VOICES);
    CHECK(sound.voice[0].active && sound.voice[0].tone_hz < 200);
    CHECK(!sound.voice[1].active);
}

/* Each post says its own number as its loudness: the one that was taken last has to show it, or it
 * was read before it was whole. */
TEST(posts_of_another_thread_arrive_whole_and_in_order) {
    start_silent();
    pthread_t poster;
    REQUIRE(pthread_create(&poster, NULL, post_numbers, NULL) == 0);
    int32_t wrong = 0;
    while (sound.taken < THREAD_POSTS) {
        float stereo[2];
        sound_mix(&sound, stereo, 1);
        wrong += sound.taken > 0 && sound.wanted_loudness != (float)sound.taken;
    }
    pthread_join(poster, NULL);
    CHECK_INT(wrong, 0);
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

static void *post_numbers(void *unused) {
    SoundStep step = { 0 };
    for (int32_t i = 1; i <= THREAD_POSTS;) {
        step.loudness = (float)i;
        i += sound_post(&sound, &step);
    }
    return unused;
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
