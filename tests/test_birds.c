/* birds: which one sings when, from where, and that none does in a storm. */
#include "check.h"

#include <string.h>

#include "birds.h"
#include "nature_fixture.h"

#define SPRING 120
#define SUMMER 200
#define WINTER 15

FIXTURE(Outdoors, outdoors_setup, outdoors_teardown)

static int32_t kind_of(const char *name) {
    for (int32_t kind = 0; kind < birds_kinds(); kind++) {
        if (!strcmp(birds_name(kind), name)) {
            return kind;
        }
    }
    return -1;
}

static bool may_sing(Outdoors *o, const char *name, int32_t day, float hour) {
    const int32_t kind = kind_of(name);
    outdoors_at(o, day, hour);
    return CHECK(kind >= 0) && birds_readiness(&o->sim, kind) > 0;
}

static int32_t notes_in(Outdoors *o, int32_t minutes) {
    Birds birds;
    birds_init(&birds, 4);
    int32_t notes = 0;
    for (int32_t i = 0; i < SECONDS(60 * minutes); i++) {
        SoundStep step = { 0 };
        birds_hear(&birds, &o->sim, &o->ears, &step);
        notes += step.strike_count;
    }
    return notes;
}

TEST_F(Outdoors, each_bird_has_its_season_and_hour) {
    CHECK(may_sing(fixture, "bush warbler", SPRING, 9));
    CHECK(!may_sing(fixture, "bush warbler", SPRING, 23));
    CHECK(!may_sing(fixture, "bush warbler", WINTER, 9));
    CHECK(may_sing(fixture, "nightjar", SUMMER, 23));
    CHECK(!may_sing(fixture, "nightjar", SUMMER, 12));
    CHECK(!may_sing(fixture, "nightjar", WINTER, 23));
    CHECK(may_sing(fixture, "owl", WINTER, 23));
    CHECK(!may_sing(fixture, "owl", WINTER, 12));
    CHECK(may_sing(fixture, "bulbul", WINTER, 10)); /* its season passes the new year */
    CHECK(may_sing(fixture, "bulbul", 300, 10));
    CHECK(!may_sing(fixture, "bulbul", SUMMER, 10));
    CHECK(may_sing(fixture, "evening cicada", SUMMER, 19));
    CHECK(!may_sing(fixture, "evening cicada", SUMMER, 12));
}

TEST_F(Outdoors, dawn_has_a_chorus_and_winter_is_quiet) {
    outdoors_at(fixture, SPRING, 5.2f);
    const int32_t dawn = notes_in(fixture, 20);
    outdoors_at(fixture, SPRING, 14);
    const int32_t day = notes_in(fixture, 20);
    outdoors_at(fixture, WINTER, 14);
    const int32_t winter = notes_in(fixture, 20);
    CHECK(day > 50);
    CHECK(dawn > 3 * day / 2);
    CHECK(winter > 0 && winter < day / 2);
}

TEST_F(Outdoors, storm_and_rain_silence_the_birds) {
    outdoors_at(fixture, SPRING, 9);
    wind_set_mean(&fixture->sim.wind, (Vec2){ 13, 0 });
    CHECK_INT(notes_in(fixture, 10), 0);
    wind_set_mean(&fixture->sim.wind, (Vec2){ 0 });
    fixture->sim.atmosphere.rain_rate_mm_h = 4;
    CHECK_INT(notes_in(fixture, 10), 0);
}

TEST_F(Outdoors, birds_sing_from_all_sides_and_from_afar) {
    Birds birds;
    birds_init(&birds, 4);
    outdoors_at(fixture, SPRING, 5.2f);
    int32_t left = 0, right = 0;
    for (int32_t i = 0; i < SECONDS(1200); i++) {
        SoundStep step = { 0 };
        birds_hear(&birds, &fixture->sim, &fixture->ears, &step);
        for (int32_t k = 0; k < step.strike_count; k++) {
            const SoundSides gain = step.strikes[k].gain;
            left += gain.left > 1.3f * gain.right;
            right += gain.right > 1.3f * gain.left;
            CHECK(gain.left * gain.left + gain.right * gain.right < 2 / (9.0f * 9.0f));
        }
    }
    CHECK(left > 50 && right > 50);
}

TEST_F(Outdoors, bird_leaves_when_she_runs_at_it) {
    Birds birds;
    birds_init(&birds, 4);
    outdoors_at(fixture, SPRING, 9);
    Bird *bird = &birds.birds[0];
    *bird = (Bird){ .songs_left = 3, .kind = 0, .at = { 74, 64, 2 }, .next_in_s = 100 };
    SoundStep step = { 0 };
    birds_hear(&birds, &fixture->sim, &fixture->ears, &step);
    CHECK_INT(bird->songs_left, 3);
    fixture->sim.world.ents[fixture->sim.hero_entity].vel = (Vec3){ 5, 0, 0 };
    birds_hear(&birds, &fixture->sim, &fixture->ears, &step);
    CHECK_INT(bird->songs_left, 0);
}

TEST_F(Outdoors, bird_is_heard_from_where_it_sits_and_no_song_is_quite_the_last_one) {
    Birds birds;
    birds_init(&birds, 4);
    outdoors_at(fixture, WINTER, 23); /* few others */
    Bird *bird = &birds.birds[0];
    *bird = (Bird){ .songs_left = 5,
                    .kind = kind_of("owl"),
                    .at = { 94, 64, 8 },
                    .pitch = 1,
                    .haste = 1,
                    .loudness = 0.1f };
    float hz[2] = { 0 };
    int32_t songs = 0;
    for (int32_t i = 0; i < SECONDS(200) && songs < 2; i++) {
        SoundStep step = { 0 };
        const bool begins = bird->note == 0;
        birds_hear(&birds, &fixture->sim, &fixture->ears, &step);
        if (begins && step.strike_count == 1 && bird->note == 1) {
            CHECK(step.strikes[0].gain.right > 2 * step.strikes[0].gain.left);
            hz[songs++] = step.strikes[0].tone_hz;
        }
    }
    CHECK_INT(songs, 2);
    CHECK_NEAR(hz[0], 410, 10);
    CHECK(fabsf(hz[0] - hz[1]) > 1e-3f);
}
