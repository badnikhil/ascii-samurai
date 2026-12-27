/* hearing: from what the simulation does to what is heard of it. */
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "check.h"

#include "hearing.h"
#include "hearing_fixture.h"
#include "scene.h"

#define STEP_FRAMES (SOUND_HZ / SIM_HZ)
#define BLADE_TONE_HZ 1366.0f /* one of her sword's own */
#define SWING_GRAINS_PER_S ((float)SOUND_HZ)

/* what all_paved says */
static FootingKind paving;

static void slope_east(Sim *sim, float slope);
static bool all_paved(Vec2 at, FootingKind *out_kind);
static SoundStrike dropped_stone(Walk *walk, float east_m);
static FootingKind kind_at(const Walk *walk, float x, float y);

FIXTURE(Walk, walk_setup, walk_teardown)

/* a walker takes some two steps a second, each a heel and a ball */
TEST_F(Walk, walk_sounds_once_for_each_heel_and_each_ball) {
    go(fixture, EAST, false, SECONDS(2));
    const StepsHeard heard = go(fixture, EAST, false, SECONDS(10));
    CHECK_NEAR(heard.landings, 20, 3);
    CHECK_NEAR(heard.sounds, 2 * heard.landings, 1); /* one may be half over */
}

TEST_F(Walk, heel_is_heard_in_the_step_in_which_it_lands) {
    bool was_down[SIDE_COUNT] = { true, true };
    int32_t landings = 0;
    for (int32_t i = 0; i < SECONDS(6); i++) {
        step(fixture, EAST, i > SECONDS(3));
        bool lands = false;
        for (int32_t side = 0; side < SIDE_COUNT; side++) {
            const bool is_down = fixture->sim.gait.foot[side].planted;
            lands = lands || (is_down && !was_down[side]);
            was_down[side] = is_down;
        }
        landings += lands;
        CHECK(!lands || fixture->heard.strike_count > 0);
    }
    CHECK(landings > 10);
}

TEST_F(Walk, who_stands_makes_no_step) {
    CHECK_INT(go(fixture, REST, false, SECONDS(5)).sounds, 0);
}

TEST_F(Walk, grass_that_falls_to_the_blade_is_heard) {
    Sim *sim = &fixture->sim;
    sow_all(&sim->grass, 90);
    Input in = input_neutral();
    in.pressed[ACT_ATTACK] = true; /* draws, and is on guard after it */
    sim_step(sim, &in);
    in.pressed[ACT_ATTACK] = false;
    go(fixture, REST, false, SECONDS(2));
    in.held[ACT_CROUCH] = in.pressed[ACT_ATTACK] = true;
    sim_step(sim, &in);
    int32_t cuts = 0, heard = 0;
    for (int32_t i = 0; i < SECONDS(1); i++) {
        step(fixture, REST, false);
        if (sim->grass.mown.shoots > 0) {
            const HearingFrom from = { .sim = sim, .screen_right = EAST };
            SoundStep with, without;
            Hearing one = fixture->hearing, other = fixture->hearing;
            hearing_step(&one, &from, &with);
            sim->grass.mown.shoots = 0;
            hearing_step(&other, &from, &without);
            heard += with.strike_count > without.strike_count;
            cuts++;
        }
    }
    CHECK(cuts >= 5);
    CHECK_INT(heard, cuts);
}

TEST_F(Walk, being_put_elsewhere_makes_no_step) {
    sim_place_hero(&fixture->sim, (Vec2){ 30, 30 });
    CHECK_INT(go(fixture, REST, false, SECONDS(1)).sounds, 0);
}

TEST_F(Walk, run_is_louder_than_a_walk_and_a_jump_louder_than_both) {
    go(fixture, EAST, false, SECONDS(2));
    const float walk_pa = go(fixture, EAST, false, SECONDS(3)).loudest_pa;
    go(fixture, EAST, true, SECONDS(2));
    const float run_pa = go(fixture, EAST, true, SECONDS(2)).loudest_pa;
    CHECK(run_pa > 1.5f * walk_pa);
    go(fixture, REST, false, SECONDS(3));
    entity_jump(&fixture->sim.world.ents[fixture->sim.hero_entity]);
    CHECK(go(fixture, REST, false, SECONDS(2)).loudest_pa > 1.5f * run_pa);
}

/* also the ones after a jump, when the leg is not yet back in its stride */
TEST_F(Walk, every_landing_can_be_heard) {
    int32_t landings = 0;
    for (int32_t i = 0; i < SECONDS(15); i++) {
        Input in;
        scene_core_walk(&in, (uint32_t)i); /* walks, runs, jumps */
        const StepsHeard heard = go_by(fixture, &in);
        landings += heard.landings;
        CHECK(heard.sounds == 0 || heard.softest_pa > 0.0006f); /* 30 dB */
    }
    CHECK(landings > 20);
}

/* down a slope of 42 degrees, where no feet hold */
TEST_F(Walk, feet_that_slide_scrape) {
    slope_east(&fixture->sim, 0.9f);
    go(fixture, REST, false, SECONDS(1));
    CHECK(vec3_len(sim_hero_motion(&fixture->sim).vel) > 1);
    const StepsHeard heard = go(fixture, REST, false, SECONDS(1));
    CHECK(heard.scrapes >= SECONDS(1) / 4);
    CHECK_INT(heard.scrapes_in_the_air, 0);
}

/* a wide block with a level top, on that same slope */
TEST_F(Walk, level_top_over_a_steep_slope_does_not_scrape) {
    Sim *sim = &fixture->sim;
    slope_east(sim, 0.9f);
    const Shape block = shape_wall((Vec3){ 40, 30, 0 }, (Vec2){ 6, 6 }, 45);
    colliders_add(&sim->colliders, &block, &SURFACE_STONE);
    entity_place(&sim->world.ents[sim->hero_entity], (Vec3){ 42, 30, 45.1f });
    go(fixture, REST, false, SECONDS(1));
    CHECK_INT(go(fixture, vec2_scale(EAST, -1), false, SECONDS(2)).scrapes, 0);
    CHECK_NEAR(sim_hero_motion(sim).pos.z, 45, 0.02);
}

/* to and fro at a run, on the level and on a slope that just holds her */
TEST_F(Walk, feet_that_hold_do_not_scrape) {
    for (int32_t i = 0; i < 2; i++) {
        slope_east(&fixture->sim, (float)i * 0.9f * SURFACE_SHORT_GRASS.friction);
        for (int32_t turn = 0; turn < 4; turn++) {
            CHECK_INT(go(fixture, vec2_scale(EAST, turn % 2 ? 1 : -1), true, SECONDS(2)).scrapes,
                      0);
        }
    }
}

/* so it was set: 67 dB of noise and 62 of tone, each a quarter up or down */
TEST_F(Walk, step_on_soil_is_as_loud_as_the_table_says) {
    go(fixture, EAST, false, SECONDS(2));
    CHECK_REL(go(fixture, EAST, false, SECONDS(5)).loudest_pa, 0.080f, 0.3);
}

TEST_F(Walk, each_ground_sounds_different) {
    static const float TONE_HZ[FOOTING_KINDS] = {
        [FOOTING_SOIL] = 72,   [FOOTING_SAND] = 58,     [FOOTING_WET_SAND] = 78,
        [FOOTING_STONE] = 165, [FOOTING_PEBBLES] = 115, [FOOTING_WOOD] = 125,
        [FOOTING_WATER] = 540, [FOOTING_SNOW] = 70,
    };
    paved = all_paved;
    for (int32_t kind = 0; kind < FOOTING_KINDS; kind++) {
        paving = (FootingKind)kind;
        sim_place_hero(&fixture->sim, (Vec2){ START_M, START_M });
        go(fixture, EAST, false, SECONDS(1));
        CHECK_REL(go(fixture, EAST, false, SECONDS(10)).tone_hz, TONE_HZ[kind], 0.035);
    }
    paved = NULL;
}

TEST_F(Walk, dry_winter_grass_is_louder_and_wet_grass_quieter) {
    sow_all(&fixture->sim.grass, 60);
    wind_set_mean(&fixture->sim.wind, (Vec2){ 6, 0 });
    go(fixture, REST, false, SECONDS(1));
    const HearingFrom from = { &fixture->sim, EAST, NULL, NULL };
    const float summer = fixture->heard.bed[SOUND_BED_GRASS].pa.left;
    fixture->sim.atmosphere.rain_rate_mm_h = 3;
    hearing_step(&fixture->hearing, &from, &fixture->heard);
    CHECK_REL(fixture->heard.bed[SOUND_BED_GRASS].pa.left, 0.5f * summer, 1e-3);
    fixture->sim.atmosphere.rain_rate_mm_h = 0;
    fixture->sim.clock.day_of_year = 20;
    hearing_step(&fixture->hearing, &from, &fixture->heard);
    CHECK_REL(fixture->heard.bed[SOUND_BED_GRASS].pa.left, sqrtf(3) * summer, 1e-3);
}

TEST_F(Walk, step_into_grass_has_the_sound_of_the_grass_too) {
    go(fixture, EAST, false, SECONDS(2));
    const float bare_hz = go(fixture, EAST, false, SECONDS(3)).brightest_hz;
    sow_all(&fixture->sim.grass, 40);
    CHECK(go(fixture, EAST, false, SECONDS(3)).brightest_hz > 1.8f * bare_hz);
}

TEST_F(Walk, footing_follows_the_ground) {
    Terrain *t = &fixture->sim.terrain;
    CHECK_INT(kind_at(fixture, 10, 10), FOOTING_SOIL);
    t->sea_level_m = 0.3f; /* over the ground */
    CHECK_INT(kind_at(fixture, 10, 10), FOOTING_WATER);
    t->sea_level_m = -0.1f;
    CHECK_INT(kind_at(fixture, 10, 10), FOOTING_WET_SAND);
    t->sea_level_m = -0.8f;
    CHECK_INT(kind_at(fixture, 10, 10), FOOTING_SAND);
    t->sea_level_m = -100;
    t->height[10 + 10 * t->posts_x] = 5;
    CHECK_INT(kind_at(fixture, 9.5f, 10), FOOTING_STONE);
    REQUIRE(terrain_add_catchments(t));
    for (int32_t i = 0; i < t->posts_x * t->posts_y; i++) {
        t->catchment[i] = (uint16_t)(60 * CATCHMENT_STEPS_PER_M); /* root of the area, m */
    }
    CHECK_INT(kind_at(fixture, 20, 20), FOOTING_PEBBLES);
}

/* a river's bed is wider than the line of posts that its water runs through */
TEST_F(Walk, footing_follows_the_map_of_the_island) {
    Sim *sim = &fixture->sim;
    const int32_t cols = sim->terrain.posts_x, rows = sim->terrain.posts_y;
    uint8_t *kinds = calloc((size_t)(cols * rows), 1);
    REQUIRE(kinds);
    kinds[10 + 10 * cols] = BIOME_RIVER;
    kinds[20 + 10 * cols] = BIOME_FOREST;
    sim->biomes = (Biomes){ .posts_x = cols, .posts_y = rows, .biome = kinds };
    CHECK_INT(kind_at(fixture, 10, 10), FOOTING_PEBBLES);
    CHECK_INT(kind_at(fixture, 20, 10), FOOTING_SOIL);
    CHECK_INT(kind_at(fixture, 30, 10), FOOTING_SOIL);
} /* the sim frees the map */

TEST_F(Walk, footing_is_what_she_stands_on) {
    static const struct {
        const SurfaceProps *surface;
        FootingKind kind;
    } BLOCKS[] = { { &SURFACE_WOOD, FOOTING_WOOD },
                   { &SURFACE_STONE, FOOTING_STONE },
                   { &SURFACE_HARD_SOIL, FOOTING_SOIL } };
    Sim *sim = &fixture->sim;
    for (int32_t i = 0; i < 3; i++) {
        const Vec3 foot = { 30 + 5 * (float)i, 30, 0 };
        const Shape block = shape_wall(foot, (Vec2){ 1, 1 }, 0.5f);
        colliders_add(&sim->colliders, &block, BLOCKS[i].surface);
        entity_place(&sim->world.ents[sim->hero_entity], (Vec3){ foot.x, foot.y, 0.6f });
        go(fixture, REST, false, SECONDS(1));
        CHECK_INT(kind_at(fixture, foot.x, foot.y), BLOCKS[i].kind);
    }
}

/* A cut to the right at a block of stone: 67 dB of swing, 71 of blow, at 1 m and give or take what
 * the speed, the hardness and chance do. */
TEST_F(Walk, her_cut_is_heard_and_its_blow_once) {
    const Shape block = shape_post((Vec3){ START_M + 1, START_M, 0 }, 0.2f, 2);
    colliders_add(&fixture->sim.colliders, &block, &SURFACE_STONE);
    Input in = input_neutral();
    in.pressed[ACT_ATTACK] = in.held[ACT_ATTACK] = true;
    int32_t blows = 0;
    float swing_pa = 0, blow_pa = 0;
    for (int32_t i = 0; i < SECONDS(1); i++) {
        go_by(fixture, &in);
        in = input_neutral();
        const SoundStep *heard = &fixture->heard;
        const bool is_blow = fixture->sim.sword.steps_since_strike == 0;
        for (int32_t k = 0; k < heard->strike_count; k++) {
            const SoundStrike *strike = &heard->strikes[k];
            blows += strike->tone_hz == BLADE_TONE_HZ;
            if (is_blow) {
                blow_pa = fmaxf(blow_pa, strike->noise_pa);
                CHECK(strike->gain.right > strike->gain.left);
            } else if (strike->tone_pa > 0 && strike->noise.grains_per_s == SWING_GRAINS_PER_S) {
                swing_pa = fmaxf(swing_pa, strike->noise_pa);
            }
        }
    }
    CHECK_INT(blows, 1);
    CHECK(swing_pa > 0.02f && swing_pa < 0.15f);
    CHECK(blow_pa > 0.05f && blow_pa < 0.2f);
}

TEST_F(Walk, stone_is_heard_where_it_falls_and_duller_in_grass) {
    const SoundStrike right = dropped_stone(fixture, 3), left = dropped_stone(fixture, -3);
    CHECK(right.gain.right > 1.5f * right.gain.left);
    CHECK(left.gain.left > 1.5f * left.gain.right);
    CHECK(right.noise_pa > 0.03f && right.noise_pa < 0.12f); /* 68 dB, of 4.4 m/s */
    sow_all(&fixture->sim.grass, 60);
    CHECK(dropped_stone(fixture, 4).noise_pa < 0.4f * right.noise_pa);
}

/* the whole way from the keys to the samples, twice */
TEST(same_seed_gives_the_same_samples_and_the_sim_does_not_notice) {
    static Scene scenes[3];
    static Hearing hearings[2];
    static Sound sounds[2];
    const SceneConfig config = { .def = scene_find("meadow"),
                                 .sim = { .seed = SEED },
                                 .cells_per_metre = 16 };
    bool all_the_same = true;
    int32_t ready = 0;
    for (; ready < 3; ready++) {
        if (!CHECK(scene_init(&scenes[ready], &config))) {
            break;
        }
    }
    for (int32_t i = 0; i < 2 && ready == 3; i++) {
        hearing_init(&hearings[i], &scenes[i].sim);
        sound_init(&sounds[i], SEED);
    }
    for (int32_t i = 0; i < SECONDS(5) && ready == 3; i++) {
        float stereo[2][SOUND_CHANNELS * STEP_FRAMES];
        Input in;
        scene_core_walk(&in, (uint32_t)i);
        scene_step(&scenes[2], &in); /* nobody listens here */
        for (int32_t run = 0; run < 2; run++) {
            scene_step(&scenes[run], &in);
            const HearingFrom from = { &scenes[run].sim, EAST, NULL, NULL };
            SoundStep heard;
            hearing_step(&hearings[run], &from, &heard);
            heard.loudness = 1;
            CHECK(sound_post(&sounds[run], &heard));
            sound_mix(&sounds[run], stereo[run], STEP_FRAMES);
        }
        all_the_same = all_the_same && memcmp(stereo[0], stereo[1], sizeof stereo[0]) == 0;
    }
    if (ready == 3) {
        CHECK(all_the_same);
        CHECK_INT(sounds[0].cut_voices, 0);
        CHECK_INT(sim_hash(&scenes[0].sim), sim_hash(&scenes[2].sim));
    }
    for (int32_t i = 0; i < ready; i++) {
        scene_shutdown(&scenes[i]);
    }
}

TEST(flat_stones_and_pond_of_the_lane_are_heard) {
    const SceneDef *lane = scene_find("lane");
    FootingKind kind = FOOTING_SOIL;
    REQUIRE(lane && lane->paved_at);
    CHECK(lane->paved_at((Vec2){ 64 - 7.6f, 64 - 0.9f }, &kind) && kind == FOOTING_STONE);
    CHECK(lane->paved_at((Vec2){ 64.75f, 61.8f }, &kind) && kind == FOOTING_WATER);
    CHECK(!lane->paved_at((Vec2){ 74, 70 }, &kind));
}

/* she stands in the middle of it */
static void slope_east(Sim *sim, float slope) {
    Terrain *t = &sim->terrain;
    for (int32_t i = 0; i < t->posts_x * t->posts_y; i++) {
        t->height[i] = slope * (float)(i % t->posts_x);
    }
    terrain_update_height_bounds(t);
    sim_place_hero(sim, (Vec2){ 40, 30 });
}

static bool all_paved(Vec2 at, FootingKind *out_kind) {
    (void)at;
    *out_kind = paving;
    return true;
}

/* its first blow, after a fall of 1 m; those before it lie still by then */
static SoundStrike dropped_stone(Walk *walk, float east_m) {
    const Vec3 from = { START_M + east_m, START_M, 1 };
    go(walk, REST, false, SECONDS(10));
    CHECK(stones_add(&walk->sim.stones, &walk->sim.bodies, from, (Vec3){ 0 }));
    for (int32_t i = 0; i < SECONDS(1); i++) {
        step(walk, REST, false);
        if (walk->heard.strike_count > 0) {
            return walk->heard.strikes[0];
        }
    }
    CHECK(false);
    return (SoundStrike){ 0 };
}

static FootingKind kind_at(const Walk *walk, float x, float y) {
    return footing_of_hero(&walk->sim, NULL, (Vec3){ x, y, 0 }).kind;
}
