/* nature: all of it together, as the game asks for it. */
#include "check.h"

#include <string.h>

#include "nature.h"
#include "nature_fixture.h"
#include "scene.h"

#define STEP_FRAMES (SOUND_HZ / SIM_HZ)
#define BENT_FROM 0.5f /* of a full sample: the limiter begins there */

FIXTURE(Outdoors, outdoors_setup, outdoors_teardown)

static void rainy_autumn_night_at_the_sea(Outdoors *o) {
    Terrain *t = &o->sim.terrain;
    for (int32_t i = 0; i < t->posts_x * t->posts_y; i++) {
        t->height[i] = 0.1f * (OUTDOORS_MIDDLE_M + 12 - (float)(i % t->posts_x));
    }
    t->sea_level_m = 0;
    outdoors_at(o, 240, 23);
    wind_set_mean(&o->sim.wind, (Vec2){ 3, 0 });
    o->sim.atmosphere.rain_rate_mm_h = 0.1f; /* crickets, birds and drops */
}

/* the same world seen from the other side of the screen: every sound changes its ear */
TEST_F(Outdoors, everything_has_its_side) {
    rainy_autumn_night_at_the_sea(fixture);
    static Nature natures[2];
    int32_t strikes = 0, beds = 0;
    for (int32_t side = 0; side < 2; side++) {
        nature_init(&natures[side], &fixture->sim);
    }
    for (int32_t i = 0; i < SECONDS(60); i++) {
        SoundStep steps[2] = { 0 };
        for (int32_t side = 0; side < 2; side++) {
            const HearingFrom from = { &fixture->sim, { side == 0 ? 1 : -1, 0 }, NULL, NULL };
            nature_hear(&natures[side], &from, &steps[side]);
        }
        CHECK_INT(steps[0].strike_count, steps[1].strike_count);
        for (int32_t k = 0; k < steps[0].strike_count; k++) {
            const SoundSides a = steps[0].strikes[k].gain, b = steps[1].strikes[k].gain;
            CHECK_REL(a.left, b.right, 1e-3);
            CHECK_REL(a.right, b.left, 1e-3);
            strikes += a.left != a.right;
        }
        for (int32_t kind = SOUND_BED_SEA; kind <= SOUND_BED_RAIN_HARD; kind++) {
            const SoundSides a = steps[0].bed[kind].pa, b = steps[1].bed[kind].pa;
            CHECK(fabsf(a.left - b.right) <= 1e-3f * a.left);
            beds += a.right > 1.2f * a.left;
        }
    }
    CHECK(strikes > 100);
    CHECK(beds > SECONDS(60)); /* the sea and its waves */
}

TEST_F(Outdoors, every_part_is_wired_in) {
    rainy_autumn_night_at_the_sea(fixture);
    static Nature nature;
    nature_init(&nature, &fixture->sim);
    bool heard[SOUND_BEDS] = { false };
    int32_t chirps = 0, drops = 0;
    const HearingFrom from = { &fixture->sim, { 1, 0 }, NULL, NULL };
    for (int32_t i = 0; i < SECONDS(60); i++) {
        SoundStep step = { 0 };
        nature_hear(&nature, &from, &step);
        for (int32_t kind = 0; kind < SOUND_BEDS; kind++) {
            heard[kind] = heard[kind] || power_of(&step.bed[kind]) > 0;
        }
        for (int32_t k = 0; k < step.strike_count; k++) {
            chirps += step.strikes[k].repeats > 0;
            drops += step.strikes[k].noise_pa > 0;
        }
    }
    CHECK(heard[SOUND_BED_SEA] && heard[SOUND_BED_BREAKER_1] && heard[SOUND_BED_BREAKER_2]);
    CHECK(heard[SOUND_BED_RAIN_SOFT] && heard[SOUND_BED_CRICKETS]);
    CHECK(chirps > 0 && drops > 0);
    CHECK(!heard[SOUND_BED_WIND]); /* that is not its own */
}

typedef struct {
    float bent_part; /* of all samples */
    uint32_t cut_voices;
} Mixed;

/* everything the game makes her hear, at full volume */
static Mixed mix_of(const Outdoors *o, int32_t seconds) {
    static Hearing hearing;
    static Nature nature;
    static Sound sound;
    hearing_init(&hearing, &o->sim);
    nature_init(&nature, &o->sim);
    sound_init(&sound, 1);
    const HearingFrom from = { &o->sim, { 1, 0 }, NULL, NULL };
    int32_t bent = 0;
    for (int32_t i = 0; i < SECONDS(seconds); i++) {
        SoundStep step;
        float stereo[STEP_FRAMES * SOUND_CHANNELS];
        hearing_step(&hearing, &from, &step);
        nature_hear(&nature, &from, &step);
        step.loudness = 1;
        CHECK(sound_post(&sound, &step));
        sound_mix(&sound, stereo, STEP_FRAMES);
        for (int32_t k = 0; k < STEP_FRAMES * SOUND_CHANNELS; k++) {
            bent += fabsf(stereo[k]) > BENT_FROM;
        }
    }
    return (Mixed){ (float)bent / (float)(SECONDS(seconds) * STEP_FRAMES * SOUND_CHANNELS),
                    sound.cut_voices };
}

TEST_F(Outdoors, storm_at_the_shore_leaves_the_limiter_alone) {
    rainy_autumn_night_at_the_sea(fixture);
    wind_set_mean(&fixture->sim.wind, (Vec2){ 14, 0 });
    fixture->sim.atmosphere.rain_rate_mm_h = 16;
    CHECK_NEAR(mix_of(fixture, 40).bent_part, 0, 0.02);
}

TEST_F(Outdoors, crickets_of_a_warm_night_have_voices_enough) {
    outdoors_at(fixture, 230, 23);
    fixture->sim.atmosphere.temp_c = 27;
    CHECK_INT(mix_of(fixture, 40).cut_voices, 0);
}

/* the whole way from the world to the samples, twice; and once without anybody to hear it */
TEST(nature_gives_the_same_samples_again_and_the_sim_does_not_notice) {
    static Scene scenes[3];
    static Nature natures[2];
    static Sound sounds[2];
    const SceneConfig config = { .def = scene_find("lane"),
                                 .sim = { .seed = 7 },
                                 .cells_per_metre = 16 };
    int32_t ready = 0;
    while (ready < 3 && CHECK(scene_init(&scenes[ready], &config))) {
        ready++;
    }
    bool same = true, silent = true;
    for (int32_t run = 0; run < 2 && ready == 3; run++) {
        nature_init(&natures[run], &scenes[run].sim);
        sound_init(&sounds[run], 7);
    }
    for (int32_t i = 0; i < SECONDS(5) && ready == 3; i++) {
        static float stereo[2][STEP_FRAMES * SOUND_CHANNELS];
        Input in;
        scene_core_walk(&in, (uint32_t)i);
        scene_step(&scenes[2], &in);
        for (int32_t run = 0; run < 2; run++) {
            scene_step(&scenes[run], &in);
            const HearingFrom from = { &scenes[run].sim, { 1, 0 }, scenes[run].def->paved_at, NULL };
            SoundStep heard = { .loudness = 1 };
            nature_hear(&natures[run], &from, &heard);
            CHECK(sound_post(&sounds[run], &heard));
            sound_mix(&sounds[run], stereo[run], STEP_FRAMES);
        }
        same = same && memcmp(stereo[0], stereo[1], sizeof stereo[0]) == 0;
        silent = silent && stereo[0][0] == 0;
    }
    if (ready == 3) {
        CHECK(same);
        CHECK(!silent);
        CHECK_INT(sim_hash(&scenes[0].sim), sim_hash(&scenes[2].sim));
    }
    for (int32_t i = 0; i < ready; i++) {
        scene_shutdown(&scenes[i]);
    }
}
