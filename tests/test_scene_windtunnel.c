/* the windtunnel scene: what its keys 1 to 4 do to the wind, and that only it draws the arrows */
#include "check.h"

#include <math.h>

#include "scene.h"

#define COLS 160
#define ROWS 90
#define SKY_ROWS 45 /* of the side view: above her head */
#define EPS_MPS 1e-3

static bool tunnel_setup(Scene *fixture);
static void press(Scene *scene, Action action);
static float speed_after(Scene *scene, Action action);
static int32_t ink_in_the_sky(const char *scene_name);

FIXTURE(Scene, tunnel_setup, scene_shutdown)

TEST_F(Scene, keys_1_and_2_step_through_the_held_speeds_and_stop_at_the_ends) {
    const WindField *wind = &fixture->sim.wind;
    CHECK(wind->mean_is_held);
    CHECK_NEAR(vec2_len(wind->mean_mps), 6.0, EPS_MPS);
    CHECK_NEAR(speed_after(fixture, ACT_DEBUG_SCENE_1), 11.0, EPS_MPS);
    CHECK_NEAR(speed_after(fixture, ACT_DEBUG_SCENE_1), 17.0, EPS_MPS);
    CHECK_NEAR(speed_after(fixture, ACT_DEBUG_SCENE_1), 17.0, EPS_MPS);
    CHECK_NEAR(speed_after(fixture, ACT_DEBUG_SCENE_2), 11.0, EPS_MPS);
    CHECK_NEAR(speed_after(fixture, ACT_DEBUG_SCENE_2), 6.0, EPS_MPS);
    CHECK_NEAR(speed_after(fixture, ACT_DEBUG_SCENE_2), 2.0, EPS_MPS);
    CHECK_NEAR(speed_after(fixture, ACT_DEBUG_SCENE_2), 0.0, EPS_MPS);
    CHECK_NEAR(speed_after(fixture, ACT_DEBUG_SCENE_2), 0.0, EPS_MPS);
}

TEST_F(Scene, key_3_turns_the_wind_an_eighth_to_the_left) {
    press(fixture, ACT_DEBUG_SCENE_3);
    CHECK_NEAR(fixture->sim.wind.mean_mps.x, 6 * cos(65 * (double)PI_F / 180), EPS_MPS);
    CHECK_NEAR(fixture->sim.wind.mean_mps.y, 6 * sin(65 * (double)PI_F / 180), EPS_MPS);
}

TEST_F(Scene, key_4_lets_the_wind_go_and_key_1_holds_it_again) {
    press(fixture, ACT_DEBUG_SCENE_4);
    CHECK(!fixture->sim.wind.mean_is_held);
    CHECK(!sim_atmosphere(&fixture->sim)->is_held); /* or the wind would not change either */
    press(fixture, ACT_DEBUG_SCENE_1);
    CHECK(fixture->sim.wind.mean_is_held);
}

TEST_F(Scene, key_1_wakes_a_dead_calm) {
    wind_set_mean(&fixture->sim.wind, (Vec2){ 0, 0 });
    CHECK_NEAR(speed_after(fixture, ACT_DEBUG_SCENE_1), 2.0, EPS_MPS);
}

TEST(arrows_are_drawn_in_the_windtunnel_and_in_no_ordinary_scene) {
    CHECK(ink_in_the_sky("windtunnel") > 0);
    CHECK_INT(ink_in_the_sky("core"), 0);
}

static bool tunnel_setup(Scene *fixture) {
    const SceneConfig config = { scene_find("windtunnel"), { .seed = 7 }, VIEW_SIDE, 16.0f };
    return scene_init(fixture, &config);
}

static void press(Scene *scene, Action action) {
    Input in = input_neutral();
    in.pressed[action] = true;
    scene_step(scene, &in);
}

static float speed_after(Scene *scene, Action action) {
    press(scene, action);
    return vec2_len(scene->sim.wind.mean_mps);
}

/* cells of the upper half of the side view that something is drawn in */
static int32_t ink_in_the_sky(const char *scene_name) {
    Scene scene;
    ViewOut out;
    int32_t ink = 0;
    const SceneConfig config = { scene_find(scene_name), { .seed = 7 }, VIEW_SIDE, 16.0f };
    if (CHECK(scene_init(&scene, &config)) && CHECK(view_out_init(&out, COLS, ROWS))) {
        scene_step(&scene, &(Input){ 0 });
        scene_draw(&scene, 1, &out);
        for (int32_t i = 0; i < SKY_ROWS * out.world.cols; i++) {
            ink += out.world.cells[i].glyph != GLYPH_NONE;
        }
        view_out_free(&out);
    }
    scene_shutdown(&scene);
    return ink;
}
