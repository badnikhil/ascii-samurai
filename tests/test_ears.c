/* ears: what the way from a thing to her does to its sound. */
#include "check.h"

#include "ears.h"

static const Ears HERS = { { 10, 20, 1.5f }, { 0, 1 } }; /* the screen's right is north */

static SoundStrike from(float east_m, float north_m);

TEST(twice_as_far_is_half_the_pressure) {
    CHECK_NEAR(from(1, 0).gain.left, 1, 1e-5);
    CHECK_NEAR(from(10, 0).gain.left, 0.1f, 1e-5);
    CHECK_NEAR(from(20, 0).gain.left, 0.05f, 1e-5);
}

TEST(thing_on_the_right_of_the_screen_is_louder_in_the_right_ear) {
    const SoundStrike right = from(0, 9), left = from(0, -9), ahead = from(9, 0);
    CHECK_NEAR(right.gain.right / right.gain.left, sqrt(10), 1e-3); /* 10 dB */
    CHECK_NEAR(left.gain.left, right.gain.right, 1e-5);
    CHECK_NEAR(ahead.gain.left, ahead.gain.right, 1e-6);
    /* the same power in both ears together */
    CHECK_NEAR(right.gain.left * right.gain.left + right.gain.right * right.gain.right,
               2 * ahead.gain.left * ahead.gain.left, 1e-5);
}

TEST(thing_in_reach_is_heard_in_both_ears) {
    for (float far_m = 0.2f; far_m <= 2; far_m += 0.2f) {
        const SoundStrike right = from(0, far_m);
        CHECK(right.gain.right <= 2.001f * right.gain.left); /* 6 dB */
        CHECK(right.gain.right > right.gain.left);
    }
}

TEST(sound_takes_its_time) {
    CHECK_NEAR(from(343, 0).delay_s, 1, 1e-4);
}

/* 0.077 dB a metre at 8 kHz: 3 dB, the corner, after 39 m */
TEST(far_things_sound_dull) {
    CHECK_NEAR(from(39, 0).air_hz, 8000, 20);
    CHECK_NEAR(from(4 * 39, 0).air_hz, 4000, 10);
}

TEST(source_in_her_ear_is_no_louder_than_a_near_one) {
    CHECK(from(0, 0).gain.left < 4);
}

static SoundStrike from(float east_m, float north_m) {
    SoundStrike strike = { 0 };
    ears_place(&HERS, (Vec3){ 10 + east_m, 20 + north_m, 1.5f }, &strike);
    return strike;
}
