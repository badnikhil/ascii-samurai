/* stone_sounds: a sound for each time a stone hits something, and only then. */
#include "check.h"

#include <math.h>

#include "stone_sounds.h"

#define POSTS 65
#define AT_M 30.0f
#define FALL_M 1.0f

static const Ears EARS = { { AT_M, AT_M, 1.5f }, { 1, 0 } };

typedef struct {
    Sim sim; /* level bare ground; she stands 14 m off */
    StoneSounds sounds;
    int32_t hits, rolls; /* so far: with a tone, and without */
    SoundStrike first, last_roll;
} Yard;

static bool yard_setup(Yard *fixture);
static void yard_teardown(Yard *fixture);
static void drop(Yard *y, float up_m);
static void wall_beside(Yard *y);
static void play(Yard *y, int32_t steps);

FIXTURE(Yard, yard_setup, yard_teardown)

/* restitution 0.3 on soil: 4.4 m/s, then 1.3, then 0.4 */
TEST_F(Yard, falling_stone_is_heard_for_each_bounce) {
    drop(fixture, FALL_M);
    play(fixture, 20);
    CHECK_INT(fixture->hits, 0); /* 0.45 s in the air */
    play(fixture, 12);
    CHECK_INT(fixture->hits, 1);
    play(fixture, 5 * SIM_HZ);
    CHECK(fixture->hits >= 2 && fixture->hits <= 3);
    const int32_t sounds = fixture->hits + fixture->rolls;
    play(fixture, SIM_HZ);
    CHECK_INT(fixture->hits + fixture->rolls, sounds); /* it lies */
}

TEST_F(Yard, higher_fall_is_louder) {
    drop(fixture, 0.2f);
    play(fixture, SIM_HZ);
    const float low_pa = fixture->first.noise_pa;
    fixture->hits = 0;
    drop(fixture, 5);
    play(fixture, 2 * SIM_HZ);
    CHECK(fixture->first.noise_pa > 1.6f * low_pa); /* 5 times as fast: 2.6 times, by 25 % each */
}

TEST_F(Yard, stone_clicks_on_stone_and_thuds_on_soil) {
    drop(fixture, FALL_M);
    play(fixture, SIM_HZ);
    CHECK(fixture->first.tone_hz < 150);
    const Shape block = shape_wall((Vec3){ AT_M, AT_M, 0 }, (Vec2){ 0.5f, 0.5f }, 0.5f);
    colliders_add(&fixture->sim.colliders, &block, &SURFACE_STONE);
    fixture->hits = 0;
    drop(fixture, 0.5f + FALL_M);
    play(fixture, SIM_HZ);
    CHECK(fixture->hits > 0);
    CHECK(fixture->first.tone_hz > 1200);
}

/* one that sleeps, and one that is awake */
TEST_F(Yard, stone_that_meets_a_stone_clicks) {
    for (int32_t wait = 1; wait <= 2 * SIM_HZ; wait += 2 * SIM_HZ - 1) {
        drop(fixture, STONE_RADIUS_M);
        play(fixture, wait);
        fixture->hits = 0;
        drop(fixture, FALL_M);
        play(fixture, SIM_HZ / 2);
        CHECK(fixture->hits > 0);
        CHECK(fixture->first.tone_hz > 1200);
        yard_teardown(fixture);
        REQUIRE(yard_setup(fixture));
    }
}

TEST_F(Yard, stone_plops_into_water) {
    fixture->sim.terrain.sea_level_m = 0.1f;
    drop(fixture, FALL_M);
    play(fixture, SIM_HZ);
    CHECK_NEAR(fixture->first.tone_hz, 360, 50);
}

TEST_F(Yard, rolling_stone_rumbles_until_it_lies) {
    drop(fixture, STONE_RADIUS_M);
    Bodies *b = &fixture->sim.bodies;
    CHECK(bodies_set_velocity(b, fixture->sim.stones.ids[0], (Vec3){ 3, 0, 0 }));
    play(fixture, SIM_HZ);
    CHECK_NEAR(fixture->rolls, SIM_HZ / 3, 3);
    CHECK(fixture->last_roll.noise_pa > 0);
    play(fixture, 60 * SIM_HZ);
    fixture->rolls = 0;
    play(fixture, SIM_HZ);
    CHECK_INT(fixture->rolls, 0);
}

/* more stones roll than a step has places, and the last of them is hit */
TEST_F(Yard, blow_is_heard_through_the_rolling_of_many) {
    Bodies *b = &fixture->sim.bodies;
    const int32_t count = SOUND_STEP_STRIKES + 4;
    for (int32_t i = 0; i < count; i++) {
        const Vec3 at = { AT_M + 0.2f * (float)i, AT_M, STONE_RADIUS_M };
        CHECK(stones_add(&fixture->sim.stones, b, at, (Vec3){ 0, 2, 0 }));
    }
    play(fixture, 2);
    CHECK(bodies_set_velocity(b, fixture->sim.stones.ids[count - 1], (Vec3){ -4, 0, 0 }));
    fixture->sounds.roll_in_steps = 1; /* now they are due */
    SoundStep heard = { 0 };
    stone_sounds_hear(&fixture->sounds, &fixture->sim, NULL, &EARS, &heard);
    CHECK_INT(heard.strike_count, SOUND_STEP_STRIKES);
    CHECK(heard.strikes[0].tone_pa > 0);
}

/* it leaves the hand at 12 m/s, and that is no blow; nor is a new stone in an old one's place */
TEST_F(Yard, throwing_makes_no_sound_of_a_blow) {
    wall_beside(fixture);
    for (int32_t i = 0; i < 2 * STONES_MAX; i++) {
        CHECK(stones_add(&fixture->sim.stones, &fixture->sim.bodies,
                         (Vec3){ AT_M + 0.3f * (float)(i % 8), AT_M + 0.3f * (float)(i / 8), 20 },
                         (Vec3){ 0, 0, 12 }));
        play(fixture, 1);
    }
    CHECK_INT(fixture->hits, 0);
}

TEST_F(Yard, stone_that_the_blade_hit_is_left_to_the_sword) {
    wall_beside(fixture);
    drop(fixture, 10);
    play(fixture, 1);
    const BodyId id = fixture->sim.stones.ids[0];
    CHECK(bodies_set_velocity(&fixture->sim.bodies, id, (Vec3){ 10, 0, 0 }));
    fixture->sim.sword.steps_since_strike = 0;
    fixture->sim.sword.last_strike.body = id;
    SoundStep heard = { 0 };
    stone_sounds_hear(&fixture->sounds, &fixture->sim, NULL, &EARS, &heard);
    CHECK_INT(heard.strike_count, 0);
    /* any other blow is heard */
    fixture->sim.sword.steps_since_strike = 1;
    CHECK(bodies_set_velocity(&fixture->sim.bodies, id, (Vec3){ -10, 0, 0 }));
    stone_sounds_hear(&fixture->sounds, &fixture->sim, NULL, &EARS, &heard);
    CHECK_INT(heard.strike_count, 1);
}

static bool yard_setup(Yard *fixture) {
    if (!sim_init_with_terrain(&fixture->sim, &(SimConfig){ .seed = 7 }, POSTS, POSTS)) {
        return false;
    }
    Sim *sim = &fixture->sim;
    sim_set_hero(sim, world_add_entity(&sim->world, (Vec3){ 0 }, HERO_RADIUS_M, HERO_HEIGHT_M));
    sim_place_hero(sim, (Vec2){ AT_M - 10, AT_M - 10 });
    stone_sounds_init(&fixture->sounds, &fixture->sim);
    return true;
}

static void yard_teardown(Yard *fixture) {
    sim_shutdown(&fixture->sim);
}

/* its middle so high */
static void drop(Yard *y, float up_m) {
    CHECK(stones_add(&y->sim.stones, &y->sim.bodies, (Vec3){ AT_M, AT_M, up_m }, (Vec3){ 0 }));
    play(y, 1); /* it is new in this step */
}

/* 15 cm west of where the stones are, and higher than they fly: it could be what they hit */
static void wall_beside(Yard *y) {
    const Shape wall = shape_wall((Vec3){ AT_M - 0.65f, AT_M, 0 }, (Vec2){ 0.5f, 3 }, 40);
    colliders_add(&y->sim.colliders, &wall, &SURFACE_STONE);
}

static void play(Yard *y, int32_t steps) {
    const Input in = input_neutral();
    for (int32_t i = 0; i < steps; i++) {
        SoundStep heard = { 0 };
        sim_step(&y->sim, &in);
        stone_sounds_hear(&y->sounds, &y->sim, NULL, &EARS, &heard);
        for (int32_t k = 0; k < heard.strike_count; k++) {
            const SoundStrike *strike = &heard.strikes[k];
            if (strike->tone_pa > 0) {
                y->first = y->hits == 0 ? *strike : y->first;
                y->hits++;
            } else {
                y->last_roll = *strike;
                y->rolls++;
            }
        }
    }
}
