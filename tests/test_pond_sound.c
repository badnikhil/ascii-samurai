/* pond_sound: a still pond, and the same one in the wind. */
#include "check.h"

#include "nature_fixture.h"
#include "pond_sound.h"

FIXTURE(Outdoors, outdoors_setup, outdoors_teardown)

static bool pond_in_the_east(Vec2 at_m, FootingKind *out_kind) {
    *out_kind = FOOTING_WATER;
    return at_m.x > OUTDOORS_MIDDLE_M + 3 && at_m.x < OUTDOORS_MIDDLE_M + 9;
}

static int32_t sounds_in(const Outdoors *o, PavedAt paved_at, int32_t seconds) {
    PondSound pond;
    pond_sound_init(&pond, 5);
    Surroundings around = { 0 };
    int32_t sounds = 0;
    for (int32_t i = 0; i < SECONDS(seconds); i++) {
        SoundStep step = { 0 };
        surroundings_follow(&around, &o->sim, paved_at, (Vec2){ o->ears.at.x, o->ears.at.y });
        pond_sound_hear(&pond, &o->sim, &around, &o->ears, &step);
        for (int32_t k = 0; k < step.strike_count; k++) {
            CHECK(step.strikes[k].gain.right > step.strikes[k].gain.left);
            sounds++;
        }
    }
    return sounds;
}

/* 0.22 tries a second, of which a quarter of the map is hit */
TEST_F(Outdoors, still_pond_plops_once_in_a_while) {
    CHECK_NEAR(sounds_in(fixture, pond_in_the_east, 600), 33, 17);
}

TEST_F(Outdoors, wind_makes_the_pond_lap) {
    const int32_t calm = sounds_in(fixture, pond_in_the_east, 120);
    wind_set_mean(&fixture->sim.wind, (Vec2){ 5, 0 });
    CHECK(sounds_in(fixture, pond_in_the_east, 120) > 10 * calm);
}

TEST_F(Outdoors, meadow_without_a_pond_does_not_lap) {
    wind_set_mean(&fixture->sim.wind, (Vec2){ 5, 0 });
    CHECK_INT(sounds_in(fixture, NULL, 120), 0);
}
