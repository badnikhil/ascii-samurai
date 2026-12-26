/* She kneels at the pond of scene koi and reaches for a fish, through the keys as in the game. */
#include "check.h"

#include <math.h>

#include "scene.h"

typedef struct {
    Scene scene;
} Pond;

static bool pond_setup(Pond *fixture);
static void pond_teardown(Pond *fixture);
FIXTURE(Pond, pond_setup, pond_teardown)

static void play(Pond *pond, float seconds, bool sinks, bool quick);
static void press_sit(Pond *pond);
static void put_fish_on_hand(Sim *sim, int32_t which, float length_m);

TEST(slow_hand_may_touch_a_fish_and_a_quick_one_may_not_come_near) {
    CHECK(koi_stir_felt(0.22f, 0) < 1);
    CHECK(koi_stir_felt(1.5f, 0.25f) > 1);
    CHECK(koi_stir_felt(1.5f, 0.5f) < 1);
}

TEST_F(Pond, she_kneels_with_her_knee_on_the_ground_and_gets_up_again) {
    Sim *sim = &fixture->scene.sim;
    press_sit(fixture);
    play(fixture, 5, false, false);
    const Vec3 *joint = sim->gait.body.joint;
    CHECK_NEAR(joint[JOINT_KNEE + SIDE_RIGHT].z, 0.07f, 0.03f);
    CHECK(joint[JOINT_PELVIS].z < 0.5f);
    const Vec3 on = vec3_sub(sim->kneel.palm[SIDE_LEFT], joint[JOINT_KNEE + SIDE_LEFT]);
    CHECK(vec3_len(on) < 0.12f);
    press_sit(fixture);
    play(fixture, 2, false, false);
    CHECK_INT(sim->kneel.state, KNEEL_NOT);
    CHECK(joint[JOINT_PELVIS].z > 0.8f);
}

TEST_F(Pond, hand_that_closes_on_a_fish_has_it_and_lets_it_go_into_the_water) {
    Sim *sim = &fixture->scene.sim;
    press_sit(fixture);
    play(fixture, 9, true, false);
    CHECK(sim->kneel.palm[SIDE_RIGHT].z < sim->koi.pond.surface_m);
    put_fish_on_hand(sim, 0, 0.40f);
    play(fixture, 0.3f, false, false);
    CHECK_INT(sim->koi_catch.hold, CATCH_IN_HAND);
    sim->koi_catch.fits = 1; /* and it is a small one: it cannot slip */
    play(fixture, 3, false, false);
    CHECK_INT(sim->koi_catch.hold, CATCH_IN_HAND);
    CHECK(sim->koi_catch.at.z > sim->koi.pond.surface_m + 0.3f);
    play(fixture, 3, true, false);
    CHECK_INT(sim->koi_catch.hold, CATCH_NONE);
    CHECK_INT(sim->koi_catch.events[CATCH_FREED].count, 1);
    CHECK(sim->koi.fish[0].now.under_m > 0);
    CHECK(koi_shore(&sim->koi.pond, sim->koi.fish[0].now.at_m) < 1);
}

TEST_F(Pond, heavy_fish_slips_out_and_falls_back) {
    Sim *sim = &fixture->scene.sim;
    press_sit(fixture);
    play(fixture, 9, true, false);
    put_fish_on_hand(sim, 0, 0.70f);
    play(fixture, 6, false, false);
    CHECK_INT(sim->koi_catch.events[CATCH_CAUGHT].count, 1);
    CHECK_INT(sim->koi_catch.events[CATCH_SLIPPED].count, 1);
    CHECK_INT(sim->koi_catch.hold, CATCH_NONE);
    CHECK(sim->koi.fish[0].now.under_m > 0);
}

TEST_F(Pond, hand_that_is_plunged_in_beside_a_fish_sends_it_away) {
    Sim *sim = &fixture->scene.sim;
    press_sit(fixture);
    play(fixture, 5, false, false);
    play(fixture, 4, true, false);
    play(fixture, 1.5f, false, false); /* the hand is over the water again */
    put_fish_on_hand(sim, 0, 0.5f);
    sim->koi.fish[0].fright_s = sim->koi.fish[0].shy_s = 0;
    play(fixture, 0.5f, true, true);
    CHECK(sim->koi.fish[0].shy_s > 0);
}

static bool pond_setup(Pond *fixture) {
    const SceneConfig config = { .def = scene_find("koi"),
                                 .sim = { .seed = 7 },
                                 .view = VIEW_WORLD,
                                 .cells_per_metre = 16 };
    return scene_init(&fixture->scene, &config);
}

static void pond_teardown(Pond *fixture) {
    scene_shutdown(&fixture->scene);
}

static void play(Pond *pond, float seconds, bool sinks, bool quick) {
    Input in = input_neutral();
    in.held[ACT_INTERACT] = sinks;
    in.held[ACT_RUN] = quick;
    for (int32_t i = 0; i < (int32_t)(seconds * SIM_HZ); i++) {
        scene_step(&pond->scene, &in);
    }
}

static void press_sit(Pond *pond) {
    Input in = input_neutral();
    in.pressed[ACT_SIT] = true;
    scene_step(&pond->scene, &in);
}

static void put_fish_on_hand(Sim *sim, int32_t which, float length_m) {
    const Vec3 palm = sim->kneel.palm[SIDE_RIGHT];
    KoiFish *fish = &sim->koi.fish[which];
    fish->length_m = length_m;
    fish->speed_mps = 0;
    fish->now.at_m = (Vec2){ palm.x, palm.y };
    fish->now.under_m = 0.05f;
    fish->prev = fish->now;
}
