/* What is heard of a fight, judged by the finished sound: steel rings, harder is louder, brighter
 * and longer; bodies and wood are dull and short; and a blade between fingers does not ring. */
#include "fight_sounds.h"

#include <math.h>
#include <string.h>

#include "bandits.h"
#include "check.h"

#define RATE SOUND_HZ
#define SECONDS 1
#define FRAMES (RATE * SECONDS)

typedef struct {
    float low, middle, high; /* power below 300 Hz, up to 1500, above */
    float late;              /* the share of all of it that comes after 0.12 s */
    float all;
} Heard;

static Heard heard(FightMeets with, float impulse_ns, float slide_mps);
static Heard measured(const SoundStep *step);
static const Ears EARS = { { 0, 0, 1.6f }, { 1, 0 } };

TEST(steel_rings_and_harder_is_louder_brighter_and_longer) {
    const Heard soft = heard(MEETS_STEEL, 2.5f, 1), hard = heard(MEETS_STEEL, 25, 1);
    CHECK(hard.all > 6 * soft.all);
    CHECK(hard.high / hard.all > soft.high / soft.all);
    CHECK(hard.late > 1.5f * soft.late);
    CHECK(hard.late > 0.10f);
    CHECK(hard.high > hard.low); /* a clash, not a thud */
}

TEST(a_blade_in_a_body_or_in_straw_is_dull_and_short) {
    const Heard steel = heard(MEETS_STEEL, 16, 2);
    const Heard body = heard(MEETS_BODY, 9, 2), straw = heard(MEETS_WOOD, 3, 2);
    CHECK(body.low > body.high);
    CHECK(body.late < 0.3f * steel.late);
    CHECK(straw.late < 0.3f * steel.late);
    CHECK(straw.high / straw.all < steel.high / steel.all);
}

TEST(between_two_fingers_nothing_rings) {
    const Heard steel = heard(MEETS_STEEL, 16, 0), skin = heard(MEETS_FINGERS, 16, 0);
    CHECK(skin.all > 0);
    CHECK(skin.high < 0.05f * steel.high);
    CHECK(skin.late < 0.02f);
    /* and in what is posted there is no tone that a blade would have */
    FightSounds sounds;
    SoundStep step = { 0 };
    fight_sounds_init(&sounds, 3);
    fight_sounds_fingers(&sounds, (Vec3){ 1, 0, 1.5f }, 1, &EARS, &step);
    CHECK(step.strike_count >= 2);
    for (int32_t i = 0; i < step.strike_count; i++) {
        const SoundStrike *strike = &step.strikes[i];
        CHECK(strike->tone_pa == 0 || strike->tone_fade_s < 0.01f ||
              (strike->tone_hz < 130 && strike->tone_fade_s < 0.08f));
    }
}

TEST(her_power_is_deep_and_a_hush_takes_all_that_sounds) {
    FightSounds sounds;
    SoundStep step = { 0 };
    fight_sounds_init(&sounds, 3);
    fight_sounds_power(&sounds, (Vec3){ 1, 0, 1 }, 1, &EARS, &step);
    const Heard power = measured(&step);
    CHECK(power.low > 20 * (power.middle + power.high));
    CHECK(power.late > 0.5f);
    step.hushed = 0.96f;
    CHECK(measured(&step).all < 0.02f * power.all);
}

/* the same two for a second, trembling on each other: one blow, then at most a scrape */
TEST(blades_that_tremble_on_each_other_are_one_blow) {
    static Fight fight;
    memset(&fight, 0, sizeof fight);
    fight.count = 2;
    fight.all[0].make.blade_m = fight.all[1].make.blade_m = BLADE_M;
    FightSounds sounds;
    fight_sounds_init(&sounds, 3);
    int32_t blows = 0;
    for (int32_t step = 0; step < 60; step++) {
        SoundStep out = { 0 };
        fight.event_count = 1;
        fight.event[0] = (FightEvent){ .with = MEETS_STEEL,
                                       .whom = 1,
                                       .at = { 1, 0, 1.4f },
                                       .impulse_ns = 1,
                                       .is_new = step % 2 == 0 };
        fight_sounds_hear(&sounds, &fight, &EARS, &out);
        blows += out.strike_count > 1;
    }
    CHECK(blows >= 1 && blows <= 15); /* not nearer than 4 steps to each other */
}

static Heard heard(FightMeets with, float impulse_ns, float slide_mps) {
    static Fight fight;
    memset(&fight, 0, sizeof fight);
    fight.count = 2;
    fight.all[0].make.blade_m = BLADE_M;
    fight.all[1].make.blade_m = bandit_blade_m(BANDIT_HEAVY);
    fight.event_count = 1;
    fight.event[0] = (FightEvent){ .with = with,
                                   .whom = 1,
                                   .at = { 1, 0, 1.4f },
                                   .impulse_ns = impulse_ns,
                                   .slide_mps = slide_mps,
                                   .is_new = true };
    FightSounds sounds;
    fight_sounds_init(&sounds, 3);
    SoundStep step = { 0 };
    fight_sounds_hear(&sounds, &fight, &EARS, &step);
    return measured(&step);
}

/* two gentle corners cut the sound in three */
static Heard measured(const SoundStep *step) {
    static Sound sound;
    static float stereo[2 * FRAMES];
    sound_init(&sound, 1);
    SoundStep now = *step;
    now.loudness = 0.2f; /* nothing near 1, where the mixer bends it */
    sound_post(&sound, &now);
    sound_mix(&sound, stereo, FRAMES);
    Heard out = { 0 };
    float low = 0, middle = 0, late = 0;
    const float to_low = 1 - expf(-TAU_F * 300 / RATE), to_middle = 1 - expf(-TAU_F * 1500 / RATE);
    for (int32_t i = 0; i < FRAMES; i++) {
        const float x = 0.5f * (stereo[2 * i] + stereo[2 * i + 1]);
        low += to_low * (x - low);
        middle += to_middle * (x - middle);
        out.low += low * low;
        out.middle += (middle - low) * (middle - low);
        out.high += (x - middle) * (x - middle);
        out.all += x * x;
        late += i > (int32_t)(0.12f * RATE) ? x * x : 0;
    }
    out.late = out.all > 0 ? late / out.all : 0;
    return out;
}
