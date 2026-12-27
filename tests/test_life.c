/* Koi and fireflies as the game has them: through a scene and its steps, and as the picture gets
 * them. What each does by itself is in test_koi.c and test_fireflies.c. */
#include "check.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "lane_set.h"
#include "look_life.h"
#include "scene.h"

#define SUMMER_DAY 172
#define WINTER_DAY 20
#define JUNE_DAY 164
#define MORNING_H 10.5
#define EVENING_H 20.75

typedef struct {
    Scene scene;
} Lane;

static bool lane_setup(Lane *fixture);
static void lane_teardown(Lane *fixture);
FIXTURE(Lane, lane_setup, lane_teardown)

static void play(Lane *lane, float seconds);
static float mean_speed(const Koi *koi);

TEST_F(Lane, koi_of_the_lane_swim_with_every_step) {
    const Sim *sim = &fixture->scene.sim;
    const Vec2 from = sim->koi.fish[0].now.at_m;
    const uint32_t before = sim_hash(sim);
    CHECK(sim->koi.count >= 5);
    play(fixture, 3);
    CHECK(vec2_len(vec2_sub(sim->koi.fish[0].now.at_m, from)) > 0.2f);
    CHECK(sim_hash(sim) != before);
}

/* the water is as warm as the season */
TEST_F(Lane, koi_hardly_move_in_winter) {
    play(fixture, 5);
    const float summer = mean_speed(&fixture->scene.sim.koi);
    scene_start_at(&fixture->scene, WINTER_DAY, MORNING_H * 3600);
    play(fixture, 20);
    const float winter = mean_speed(&fixture->scene.sim.koi);
    printf("    %.2f m/s in June, %.2f in January\n", (double)summer, (double)winter);
    CHECK(winter < 0.4f * summer);
}

TEST_F(Lane, fireflies_come_out_on_a_june_evening_round_the_house_and_not_in_it) {
    scene_start_at(&fixture->scene, JUNE_DAY, EVENING_H * 3600);
    const Sim *sim = &fixture->scene.sim;
    const Vec2 lane = LANE_AT_M;
    int32_t inside = 0, on_water = 0;
    const int32_t seconds = test_part(60);
    for (int32_t s = 0; s < seconds; s++) {
        play(fixture, 1);
        for (int32_t i = 0; i < FIREFLIES_MAX; i++) {
            const Firefly *fly = &sim->fireflies.fly[i];
            const Vec2 at = { fly->now.x - lane.x, fly->now.y - lane.y };
            inside += fly->out > 0 && at.x > LANE_HOUSE_WEST_M && at.x < LANE_HOUSE_EAST_M &&
                      at.y > LANE_HOUSE_SOUTH_M && at.y < LANE_HOUSE_NORTH_M;
            on_water += fly->out > 0 && !fly->flies &&
                        koi_shore(&sim->koi.pond, (Vec2){ fly->now.x, fly->now.y }) < 1;
        }
    }
    CHECK(sim->fireflies.out_count > 50);
    CHECK_INT(inside, 0);
    CHECK_INT(on_water, 0);
}

/* tossed and hurled in from all sides: it goes under once, with one ring, and stays there */
TEST_F(Lane, stone_in_the_pond_stays_in_the_pond) {
    Sim *sim = &fixture->scene.sim;
    const KoiPond *pond = &sim->koi.pond;
    sim->knocker.is_there = false; /* what it pours makes rings too */
    for (int32_t i = 0; i < 6; i++) {
        const Vec2 way = vec2_rot((Vec2){ 1, 0 }, (float)i);
        const Vec3 hand = { pond->middle_m.x - way.x, pond->middle_m.y - way.y,
                            pond->surface_m + 1.5f };
        REQUIRE(stones_add(&sim->stones, &sim->bodies, hand,
                           (Vec3){ 2 * way.x, 2 * way.y, i % 2 ? -8 : 1.5f }));
        const BodyId stone = sim->stones.ids[i];
        const uint32_t rung = sim->koi.rung;
        bool is_under = false, came_up = false;
        for (int32_t step = 0; step < 4 * SIM_HZ; step++) {
            play(fixture, SIM_DT_S);
            const bool covered = koi_covers(pond, bodies_pos_at(&sim->bodies, stone, 1));
            came_up = came_up || (is_under && !covered);
            is_under = covered;
        }
        CHECK(is_under);
        CHECK(!came_up);
        int32_t splashes = 0;
        for (uint32_t ring = rung; ring < sim->koi.rung; ring++) {
            splashes += sim->koi.rings[ring % KOI_RINGS].strength > 1;
        }
        CHECK_INT(splashes, 1);
    }
}

TEST_F(Lane, picture_between_two_steps_has_the_fish_between_them) {
    static LookLife life[3];
    play(fixture, 1);
    for (int32_t i = 0; i < 3; i++) {
        look_life_collect(&life[i], &fixture->scene.sim, (Vec3){ 0, 0, 0 }, 0.5f * (float)i);
    }
    CHECK_INT(life[0].koi_count, fixture->scene.sim.koi.count);
    const float way = life[2].koi[0].at.x - life[0].koi[0].at.x;
    CHECK(fabsf(way) > 0);
    CHECK_NEAR(life[1].koi[0].at.x - life[0].koi[0].at.x, way / 2, 1e-4);
}

/* on the ground below it, and the less the farther away */
TEST_F(Lane, firefly_throws_light_round_it) {
    static LookLife life;
    Fireflies *flies = &fixture->scene.sim.fireflies;
    memset(flies, 0, sizeof *flies);
    const float ground = terrain_height(&fixture->scene.sim.terrain, 60, 60);
    flies->out_count = 1;
    flies->fly[0] = (Firefly){ .now = { 60, 60, ground + 0.5f },
                               .prev = { 60, 60, ground + 0.5f },
                               .out = 1,
                               .glow = 1,
                               .prev_glow = 1 };
    look_life_collect(&life, &fixture->scene.sim, (Vec3){ 60, 60, ground }, 1);
    CHECK_INT(life.fly_count, 1);
    const int32_t middle = LOOK_FLY_LIGHT_COLS / 2 * (LOOK_FLY_LIGHT_COLS + 1);
    CHECK(life.light[middle] > 0.2f);
    CHECK(life.light[middle + 3] < 0.5f * life.light[middle]);
    CHECK_NEAR(life.light[middle + 10], 0, 0);
}

static bool lane_setup(Lane *fixture) {
    const SceneConfig config = { .def = scene_find("lane"),
                                 .sim = { .seed = 7 },
                                 .cells_per_metre = 16 };
    if (!scene_init(&fixture->scene, &config)) {
        return false;
    }
    scene_start_at(&fixture->scene, SUMMER_DAY, MORNING_H * 3600);
    return true;
}

static void lane_teardown(Lane *fixture) {
    scene_shutdown(&fixture->scene);
}

static void play(Lane *lane, float seconds) {
    const Input still = input_neutral();
    for (int32_t i = 0; i < (int32_t)lroundf(seconds * SIM_HZ); i++) {
        scene_step(&lane->scene, &still);
    }
}

static float mean_speed(const Koi *koi) {
    float sum = 0;
    for (int32_t i = 0; i < koi->count; i++) {
        sum += koi->fish[i].speed_mps;
    }
    return sum / (float)koi->count;
}
