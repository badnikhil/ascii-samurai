/* hearing: from what the simulation does to what is heard of it. */
#include "check.h"

#include <math.h>
#include <string.h>

#include "grass_fixture.h"
#include "hearing.h"
#include "scene.h"

#define SEED 7u
#define POSTS 65
#define START_M 20.0f
#define STEP_FRAMES (SOUND_HZ / SIM_HZ)
#define SECONDS(s) ((int32_t)((s) * SIM_HZ))

static const Vec2 EAST = { 1, 0 }, NORTH = { 0, 1 }, REST = { 0, 0 };

typedef struct {
    Sim sim; /* level bare ground, no wind, she stands on it */
    Hearing hearing;
    SoundStep heard; /* in the last step */
} Walk;

typedef struct { /* over some steps */
    int32_t sounds, landings;
    float loudest_pa, softest_pa; /* of a strike, its parts together, at 1 m */
    float brightest_hz;
} StepsHeard;

static bool walk_setup(Walk *fixture);
static void walk_teardown(Walk *fixture);
static void step(Walk *walk, Vec2 move, bool runs);
static StepsHeard go(Walk *walk, Vec2 move, bool runs, int32_t steps);
static StepsHeard go_by(Walk *walk, const Input *in);
static float wind_pa(const Walk *walk);
static float mean_wind_pa(Walk *walk, float mps);
static float mean_rustle_pa(Walk *walk, Vec2 move, int32_t steps);
static void sow_all(Grass *grass, uint8_t length_cm);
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
    Terrain *t = &fixture->sim.terrain;
    for (int32_t i = 0; i < t->posts_x * t->posts_y; i++) {
        t->height[i] = 0.9f * (float)(i % t->posts_x);
    }
    terrain_update_height_bounds(t);
    sim_place_hero(&fixture->sim, (Vec2){ 40, 30 });
    go(fixture, REST, false, SECONDS(1));
    CHECK(vec3_len(sim_hero_motion(&fixture->sim).vel) > 1);
    CHECK(go(fixture, REST, false, SECONDS(1)).sounds >= SECONDS(1) / 2);
}

/* her ears are at 0.68 of the wind at 10 m; the pressure goes with the speed to the 2.27 */
TEST_F(Walk, wind_is_louder_the_harder_it_blows) {
    const float breeze = mean_wind_pa(fixture, 5), gale = mean_wind_pa(fixture, 15);
    CHECK(mean_wind_pa(fixture, 1) < breeze);
    CHECK_REL(gale / breeze, powf(3, 2.27f), 0.35); /* gusts are not the same twice */
}

TEST_F(Walk, wind_sounds_higher_the_harder_it_blows) {
    mean_wind_pa(fixture, 3);
    const float breeze_hz = fixture->heard.bed[SOUND_BED_WIND].noise.high_hz;
    mean_wind_pa(fixture, 15);
    CHECK(fixture->heard.bed[SOUND_BED_WIND].noise.high_hz > 2 * breeze_hz);
}

TEST_F(Walk, runner_hears_the_calm_air_she_runs_through) {
    step(fixture, REST, false);
    const float standing = wind_pa(fixture);
    go(fixture, EAST, true, SECONDS(4));
    CHECK(wind_pa(fixture) > 3 * standing);
}

TEST_F(Walk, air_is_heard_a_little_when_none_passes_her) {
    step(fixture, REST, false);
    CHECK_NEAR(wind_pa(fixture), 0.0006f, 0.0001); /* 30 dB */
}

/* the ear behind the head, seen from the wind, is the loud one */
TEST_F(Walk, wind_across_the_screen_is_louder_in_the_lee) {
    wind_set_mean(&fixture->sim.wind, (Vec2){ 8, 0 }); /* to the right */
    step(fixture, REST, false);
    const SoundSides pa = fixture->heard.bed[SOUND_BED_WIND].pa;
    CHECK(pa.right > 1.5f * pa.left);
}

TEST_F(Walk, grass_rustles_when_it_moves_and_only_then) {
    CHECK_NEAR(mean_rustle_pa(fixture, REST, 1), 0, 0.0); /* bare */
    sow_all(&fixture->sim.grass, 60);
    go(fixture, REST, false, SECONDS(4));
    const float calm = mean_rustle_pa(fixture, REST, SECONDS(1));
    const float legs = mean_rustle_pa(fixture, EAST, SECONDS(3));
    CHECK(legs > 20 * calm);
    go(fixture, REST, false, SECONDS(4));
    wind_set_mean(&fixture->sim.wind, (Vec2){ 4, 0 });
    const float breeze = mean_rustle_pa(fixture, REST, SECONDS(5));
    wind_set_mean(&fixture->sim.wind, (Vec2){ 9, 0 });
    CHECK(breeze > 5 * calm);
    CHECK(mean_rustle_pa(fixture, REST, SECONDS(5)) > 1.5f * breeze);
}

TEST_F(Walk, dry_winter_grass_is_louder_and_wet_grass_quieter) {
    sow_all(&fixture->sim.grass, 60);
    wind_set_mean(&fixture->sim.wind, (Vec2){ 6, 0 });
    go(fixture, REST, false, SECONDS(1));
    const HearingFrom from = { &fixture->sim, EAST, NULL };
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
}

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
            const HearingFrom from = { &scenes[run].sim, EAST, NULL };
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
        CHECK_INT(sounds[0].dropped_strikes, 0);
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

static bool walk_setup(Walk *fixture) {
    Sim *sim = &fixture->sim;
    if (!sim_init_with_terrain(sim, &(SimConfig){ .seed = SEED }, POSTS, POSTS)) {
        return false;
    }
    sim_set_hero(sim, world_add_entity(&sim->world, (Vec3){ 0 }, HERO_RADIUS_M, HERO_HEIGHT_M));
    sim_place_hero(sim, (Vec2){ START_M, START_M });
    wind_set_mean(&sim->wind, REST);
    hearing_init(&fixture->hearing, sim);
    return true;
}

static void walk_teardown(Walk *fixture) {
    sim_shutdown(&fixture->sim);
}

static void step(Walk *walk, Vec2 move, bool runs) {
    go(walk, move, runs, 1);
}

static StepsHeard go(Walk *walk, Vec2 move, bool runs, int32_t steps) {
    StepsHeard all = { .softest_pa = INFINITY };
    Input in = input_neutral();
    in.move = move;
    in.held[ACT_RUN] = runs;
    for (int32_t i = 0; i < steps; i++) {
        const StepsHeard one = go_by(walk, &in);
        all.landings += one.landings;
        all.sounds += one.sounds;
        all.loudest_pa = fmaxf(all.loudest_pa, one.loudest_pa);
        all.softest_pa = fminf(all.softest_pa, one.softest_pa);
        all.brightest_hz = fmaxf(all.brightest_hz, one.brightest_hz);
    }
    return all;
}

/* one step of the simulation */
static StepsHeard go_by(Walk *walk, const Input *in) {
    const Foot *foot = walk->sim.gait.foot;
    const bool was_down[SIDE_COUNT] = { foot[0].planted, foot[1].planted };
    sim_step(&walk->sim, in);
    hearing_step(&walk->hearing, &(HearingFrom){ &walk->sim, EAST, NULL }, &walk->heard);
    StepsHeard heard = { .sounds = walk->heard.strike_count, .softest_pa = INFINITY };
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        heard.landings += foot[side].planted && !was_down[side];
    }
    for (int32_t i = 0; i < walk->heard.strike_count; i++) {
        const SoundStrike *strike = &walk->heard.strikes[i];
        const float pa = strike->tone_pa + strike->noise_pa;
        heard.loudest_pa = fmaxf(heard.loudest_pa, pa);
        heard.softest_pa = fminf(heard.softest_pa, pa);
        heard.brightest_hz = fmaxf(heard.brightest_hz, strike->noise.high_hz);
    }
    return heard;
}

static float wind_pa(const Walk *walk) {
    const SoundSides pa = walk->heard.bed[SOUND_BED_WIND].pa;
    return 0.5f * (pa.left + pa.right);
}

static float mean_wind_pa(Walk *walk, float mps) {
    float sum = 0;
    wind_set_mean(&walk->sim.wind, vec2_scale(NORTH, mps));
    for (int32_t i = 0; i < SECONDS(8); i++) {
        step(walk, REST, false);
        sum += wind_pa(walk);
    }
    return sum / (float)SECONDS(8);
}

static float mean_rustle_pa(Walk *walk, Vec2 move, int32_t steps) {
    float sum = 0;
    for (int32_t i = 0; i < steps; i++) {
        step(walk, move, false);
        sum += walk->heard.bed[SOUND_BED_GRASS].pa.left;
    }
    return sum / (float)steps;
}

static void sow_all(Grass *grass, uint8_t length_cm) {
    plant_evenly(grass, length_cm, length_cm);
    grass->is_sown = true;
    grass_fields_changed(grass);
}

static FootingKind kind_at(const Walk *walk, float x, float y) {
    return footing_of_hero(&walk->sim, (Vec3){ x, y, 0 }).kind;
}
