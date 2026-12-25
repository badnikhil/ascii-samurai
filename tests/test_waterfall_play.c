/* The waterfall in the running game: that the systems ask it. What it is made of: test_waterfall.c
 */
#include "check.h"

#include <math.h>

#include "hearing.h"
#include "physics_constants.h"
#include "scene.h"

#define SECONDS(s) ((int32_t)((s) * SIM_HZ))
#define STONE_M 0.05f
#define STONE_KG 1.3f

typedef Scene Place;
static bool place_setup(Place *fixture);
static void place_teardown(Place *fixture);
static void wait(Scene *scene, int32_t steps);
static BodyId stone_at(Scene *scene, Vec2 local, float up_m);
static float after_a_click(Scene *scene, float clicks);

FIXTURE(Place, place_setup, place_teardown)

TEST_F(Place, whoever_stands_there_hears_it) {
    static Hearing hearing;
    static SoundStep near, far;
    hearing_init(&hearing, &fixture->sim);
    const HearingFrom from = { .sim = &fixture->sim, .screen_right = { 0.866f, -0.5f } };
    hearing_step(&hearing, &from, &near);
    CHECK(near.bed[SOUND_BED_FALL_ROAR].pa.left > 0.02f);
    CHECK(near.bed[SOUND_BED_FALL_HISS].pa.left > 0.005f);
    sim_place_hero(&fixture->sim, waterfall_world(&fixture->sim.waterfall, (Vec2){ 60, 0 }));
    hearing_step(&hearing, &from, &far);
    CHECK(far.bed[SOUND_BED_FALL_ROAR].pa.left < near.bed[SOUND_BED_FALL_ROAR].pa.left / 3);
}

TEST_F(Place, rain_fills_it_and_is_part_of_the_state) {
    wait(fixture, 70);
    CHECK_NEAR(fixture->sim.waterfall.fullness, 1, 1e-4);
    sim_hold_weather(&fixture->sim, REGIME_HEAVY_RAIN);
    wait(fixture, 70);
    CHECK(fixture->sim.waterfall.fullness > 1.5f);
    const uint32_t hash = sim_hash(&fixture->sim);
    fixture->sim.waterfall.fullness = 1;
    CHECK(sim_hash(&fixture->sim) != hash);
}

/* so nothing grows in it, and it sounds and splashes as a river does */
TEST_F(Place, its_bed_is_a_river_on_the_map) {
    const Waterfall *fall = &fixture->sim.waterfall;
    int32_t dry = 0;
    for (int32_t i = 0; i < fall->line_count; i++) {
        const Vec2 at = fall->line[i].at;
        const int32_t post = (int32_t)(at.x + 0.5f) + (int32_t)(at.y + 0.5f) * ISLAND_POSTS;
        const bool is_seen = fall->line[i].along_m > 1 || fall->line[i].along_m < -5;
        dry +=
            is_seen && fall->line[i].full > 0.5f && fixture->sim.biomes.biome[post] != BIOME_RIVER;
    }
    CHECK_INT(dry, 0);
}

TEST_F(Place, the_pieces_that_lie_there_are_solid) {
    for (int32_t i = 0; i < FALLEN_COLUMNS; i++) {
        const FallenColumn *piece = &fixture->sim.fall_rock.fallen[i];
        const Vec3 middle = vec3_lerp(piece->from, piece->to, 0.5f);
        ColliderId near[64];
        const int32_t count = colliders_query_circle(&fixture->sim.colliders,
                                                     (Vec2){ middle.x, middle.y }, 0.05f, near, 64);
        int32_t own = 0;
        for (int32_t k = 0; k < count; k++) {
            own += near[k] >= fixture->sim.fall_rock.count;
        }
        CHECK(own > 0);
    }
}

/* a stone of 1.3 kg loses four tenths of its weight in water */
TEST_F(Place, a_stone_sinks_slower_than_it_falls_and_comes_to_rest) {
    const BodyId wet = stone_at(fixture, (Vec2){ 4.5f, 0 }, -0.10f);
    const BodyId dry = stone_at(fixture, (Vec2){ 4.5f, 0 }, 3);
    REQUIRE(wet != BODY_NONE && dry != BODY_NONE);
    wait(fixture, 15);
    const Bodies *bodies = &fixture->sim.bodies;
    CHECK(bodies->vel_z[wet] < -0.3f);
    CHECK(bodies->vel_z[wet] > 0.75f * bodies->vel_z[dry]);
    wait(fixture, SECONDS(20));
    CHECK(bodies->flags[wet] & BODY_ASLEEP);
}

TEST_F(Place, the_camera_steps_back_there) {
    Scene *scene = fixture;
    const Input still = input_neutral();
    scene_step(scene, &still);
    CHECK(scene->orbit.distance_m > 30);
    const float up_m = scene->orbit.follow.z - scene->sim.world.ents[scene->marker].pos.z;
    CHECK(up_m > 2 && up_m < 6);
    /* it glides: as she comes nearer nothing jumps */
    float last = 0;
    for (float x = 30; x > -1; x -= 0.05f) {
        const float share = waterfall_draws_the_eye(
            &scene->sim.waterfall, waterfall_world(&scene->sim.waterfall, (Vec2){ x, 0.5f }));
        CHECK(fabsf(share - last) < 0.02f);
        last = share;
    }
}

TEST_F(Place, a_click_goes_from_what_he_sees) {
    wait(fixture, SECONDS(3));
    const float before_m = fixture->orbit.distance_m;
    CHECK_NEAR(after_a_click(fixture, -1), before_m * 1.12f, 0.1);
    CHECK_NEAR(after_a_click(fixture, 1), before_m, 0.1);
}

TEST_F(Place, a_distance_of_his_own_stays) {
    const Waterfall *fall = &fixture->sim.waterfall;
    sim_place_hero(&fixture->sim, waterfall_world(fall, (Vec2){ 40, 0 }));
    wait(fixture, SECONDS(3));
    const float own_m = after_a_click(fixture, 12);
    CHECK(own_m < 8);
    sim_place_hero(&fixture->sim, waterfall_world(fall, (Vec2){ 8, -2.5f }));
    wait(fixture, SECONDS(3));
    CHECK_NEAR(fixture->orbit.distance_m, own_m, 0.05);
    sim_place_hero(&fixture->sim, waterfall_world(fall, (Vec2){ 40, 0 }));
    wait(fixture, SECONDS(1));
    sim_place_hero(&fixture->sim, waterfall_world(fall, (Vec2){ 8, -2.5f }));
    wait(fixture, SECONDS(3)); /* also when he comes back */
    CHECK_NEAR(fixture->orbit.distance_m, own_m, 0.05);
    Input usual = input_neutral(); /* the zoom key, back at the usual distance, gives it up */
    usual.pressed[ACT_ZOOM] = true;
    scene_step(fixture, &usual);
    scene_step(fixture, &usual);
    wait(fixture, SECONDS(3));
    CHECK(fixture->orbit.distance_m > 30);
}

static bool place_setup(Place *fixture) {
    const SceneConfig config = { .def = scene_find("waterfall"),
                                 .sim = { .seed = 7 },
                                 .view = VIEW_WORLD,
                                 .cells_per_metre = 16 };
    return scene_init(fixture, &config);
}

static void place_teardown(Place *fixture) {
    scene_shutdown(fixture);
}

static void wait(Scene *scene, int32_t steps) {
    const Input still = input_neutral();
    for (int32_t i = 0; i < steps; i++) {
        scene_step(scene, &still);
    }
}

/* up_m over the pool */
static BodyId stone_at(Scene *scene, Vec2 local, float up_m) {
    const Vec2 at = waterfall_world(&scene->sim.waterfall, local);
    const Vec3 from = { at.x, at.y, scene->sim.waterfall.level_m + up_m };
    const BodySpawn stone = body_spawn_sphere(from, STONE_M, STONE_KG);
    return bodies_add(&scene->sim.bodies, &stone);
}

/* how far off the camera stands three seconds later */
static float after_a_click(Scene *scene, float clicks) {
    Input turn = input_neutral();
    turn.wheel = clicks;
    scene_step(scene, &turn);
    wait(scene, SECONDS(3));
    return scene->orbit.distance_m;
}
