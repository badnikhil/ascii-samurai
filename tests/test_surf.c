/* surf: how the sea sounds from different places and in different winds. */
#include "check.h"

#include "nature_fixture.h"
#include "surf.h"

typedef struct {            /* over some time */
    float breakers, murmur; /* mean power at the two ears together */
    float to_right_db;      /* of all of it */
    float murmur_high_hz;
    float loudest, softest; /* mean of a second, breakers alone */
} SeaHeard;

FIXTURE(Outdoors, outdoors_setup, outdoors_teardown)

/* the sea is all that lies more than `far_m` east of her */
static void sea_in_the_east(Outdoors *o, float far_m) {
    Terrain *t = &o->sim.terrain;
    for (int32_t i = 0; i < t->posts_x * t->posts_y; i++) {
        const float x = (float)(i % t->posts_x);
        t->height[i] = 0.1f * (OUTDOORS_MIDDLE_M + far_m - x);
    }
    t->sea_level_m = 0;
    o->ears.at.z = terrain_height(t, o->ears.at.x, o->ears.at.y) + STATURE_M;
}

static SeaHeard listen(const Outdoors *o, int32_t seconds) {
    Surf surf;
    surf_init(&surf, 3);
    SeaHeard heard = { .softest = INFINITY };
    float left = 0, right = 0;
    for (int32_t s = 0; s < seconds; s++) {
        float second = 0;
        for (int32_t i = 0; i < SIM_HZ; i++) {
            SoundStep step = { 0 };
            surf_hear(&surf, &o->sim, &o->ears, &step);
            for (int32_t kind = SOUND_BED_SEA; kind <= SOUND_BED_BREAKER_2; kind++) {
                left += step.bed[kind].pa.left * step.bed[kind].pa.left;
                right += step.bed[kind].pa.right * step.bed[kind].pa.right;
            }
            second +=
                power_of(&step.bed[SOUND_BED_BREAKER_1]) + power_of(&step.bed[SOUND_BED_BREAKER_2]);
            heard.murmur += power_of(&step.bed[SOUND_BED_SEA]);
            heard.murmur_high_hz = step.bed[SOUND_BED_SEA].noise.high_hz;
        }
        heard.breakers += second;
        if (s >= 10) { /* the first wave takes its time */
            heard.loudest = fmaxf(heard.loudest, second);
            heard.softest = fminf(heard.softest, second);
        }
    }
    heard.to_right_db = 10 * log10f(right / left);
    heard.breakers /= (float)(seconds * SIM_HZ);
    heard.murmur /= (float)(seconds * SIM_HZ);
    return heard;
}

static float all_of(SeaHeard heard) {
    return heard.breakers + heard.murmur;
}

TEST_F(Outdoors, land_without_a_sea_is_silent) {
    CHECK_NEAR(all_of(listen(fixture, 5)), 0, 0.0);
}

/* a straight shore is a line: its power goes with 1 / r. The shore here is 128 m long and ends,
 * and one way in 15 degrees is asked, so not to the letter. */
TEST_F(Outdoors, sea_gets_weaker_with_the_distance) {
    sea_in_the_east(fixture, 8);
    const float near = all_of(listen(fixture, 120));
    sea_in_the_east(fixture, 32);
    CHECK_REL(near / all_of(listen(fixture, 120)), 4, 0.35);
}

TEST_F(Outdoors, waves_come_one_by_one_near_the_shore_and_run_together_far_from_it) {
    sea_in_the_east(fixture, 8);
    const SeaHeard near = listen(fixture, 90);
    CHECK(near.breakers > 5 * near.murmur);
    CHECK(near.loudest > 15 * near.softest);
    /* the shore of the test world ends at 64 m, so she goes away from it to the west */
    sea_in_the_east(fixture, 60);
    fixture->ears.at.x -= 60;
    const SeaHeard far = listen(fixture, 90);
    CHECK(far.murmur > 5 * far.breakers);
    CHECK(far.murmur_high_hz < 0.8f * near.murmur_high_hz);
}

TEST_F(Outdoors, wind_makes_the_sea_louder) {
    sea_in_the_east(fixture, 8);
    wind_set_mean(&fixture->sim.wind, (Vec2){ 4, 0 });
    const float breeze = all_of(listen(fixture, 120));
    wind_set_mean(&fixture->sim.wind, (Vec2){ 10, 0 });
    CHECK(all_of(listen(fixture, 120)) > 1.4f * breeze); /* RANGE_POWER: little, for the mix */
}

TEST_F(Outdoors, sea_is_heard_from_its_side) {
    sea_in_the_east(fixture, 8);
    CHECK(listen(fixture, 60).to_right_db > 3);
    fixture->ears.right = (Vec2){ -1, 0 }; /* the camera has turned round */
    CHECK(listen(fixture, 60).to_right_db < -3);
}

/* a wade: the shore is behind her now, and near */
TEST_F(Outdoors, she_hears_the_waves_also_from_the_water) {
    sea_in_the_east(fixture, -6);
    const SeaHeard heard = listen(fixture, 60);
    CHECK(heard.breakers > 0);
    CHECK(heard.to_right_db < -3);
}

/* no two waves are the same time apart */
TEST_F(Outdoors, waves_do_not_come_by_the_clock) {
    sea_in_the_east(fixture, 8);
    Surf surf;
    surf_init(&surf, 3);
    float shortest = INFINITY, longest = 0, since_s = 0;
    int32_t waves = 0, last = 0;
    for (int32_t i = 0; i < SECONDS(300); i++) {
        SoundStep step = { 0 };
        surf_hear(&surf, &fixture->sim, &fixture->ears, &step);
        since_s += SIM_DT_S;
        if (surf.next_breaker != last) {
            shortest = waves > 0 ? fminf(shortest, since_s) : shortest;
            longest = waves > 0 ? fmaxf(longest, since_s) : longest;
            last = surf.next_breaker;
            waves++;
            since_s = 0;
        }
    }
    CHECK_NEAR(waves, 60, 8); /* 5 s in a calm */
    CHECK(longest > 1.5f * shortest);
}
