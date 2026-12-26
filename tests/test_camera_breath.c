/* the camera of the world view that comes nearer and goes back by itself */
#include "check.h"

#include <math.h>

#include "scene.h"

#define USUAL_M 24.0f
#define SOFT_MPS 0.35f /* the most its own speed may change in one step: no jerk */
#define GLIDE_M 1.5f   /* the most it moves in one step, also when he asks for another distance */

static bool scene_setup(Scene *scene);
static float after(Scene *scene, float seconds, Vec2 move);
static float press(Scene *scene, Action action);

FIXTURE(Scene, scene_setup, scene_shutdown)

TEST_F(Scene, camera_comes_nearer_for_sword_and_rest_and_goes_back_for_a_run) {
    const float yaw_rad = fixture->orbit.yaw_rad;
    CHECK_NEAR(after(fixture, 3.5f, (Vec2){ 0, 0 }), USUAL_M, 0.01);
    CHECK_NEAR(after(fixture, 6, (Vec2){ 0, 0 }), 0.75f * USUAL_M, 0.1); /* she has stood */
    CHECK_NEAR(after(fixture, 6, (Vec2){ 0, 1 }), 1.15f * USUAL_M, 0.3); /* she runs */
    after(fixture, 1, (Vec2){ 0, 0 });
    press(fixture, ACT_ATTACK);
    CHECK_NEAR(after(fixture, 3.4f, (Vec2){ 0, 0 }), 0.75f * USUAL_M, 0.8); /* no 4 s of rest */
    CHECK(fixture->orbit.yaw_rad == yaw_rad);
}

TEST_F(Scene, the_wheel_goes_from_what_he_sees_and_the_camera_stays_there) {
    after(fixture, 10, (Vec2){ 0, 0 });
    Input click = input_neutral();
    click.wheel = 1;
    scene_step(fixture, &click);
    const float own_m = 0.75f * USUAL_M / 1.12f;
    CHECK_NEAR(after(fixture, 8, (Vec2){ 0, 0 }), own_m, 0.1);
    CHECK_NEAR(after(fixture, 4, (Vec2){ 0, 1 }), own_m, 0.1);
    press(fixture, ACT_ZOOM); /* close, and back at the usual distance it breathes again */
    press(fixture, ACT_ZOOM);
    CHECK_NEAR(after(fixture, 10, (Vec2){ 0, 0 }), 0.75f * USUAL_M, 0.1);
}

TEST(a_hard_blow_pushes_the_camera_a_little_and_it_comes_back) {
    const CameraBreath breath = { .wish = { .kicks = true } }, calm = { 0 };
    float most = 0;
    for (int32_t step = 0; step < 60; step++) {
        most = fmaxf(most, camera_breath_kick(&breath, step));
        CHECK(camera_breath_kick(&calm, step) == 0);
    }
    CHECK(most > 0.01f && most < 0.02f);
    CHECK(camera_breath_kick(&breath, 1) == 0 && camera_breath_kick(&breath, 30) < 1e-4f);
}

static bool scene_setup(Scene *scene) {
    const SceneConfig config = { .def = scene_find("flat"),
                                 .sim = { .seed = 7 },
                                 .view = VIEW_WORLD,
                                 .cells_per_metre = 16 };
    if (!scene_init(scene, &config)) {
        return false;
    }
    scene_set_camera_breath(scene, (CameraBreathWish){ 25, 15, true });
    return true;
}

/* how far off the camera is then; on the way there it never jumps */
static float after(Scene *scene, float seconds, Vec2 move) {
    Input in = input_neutral();
    in.move = move;
    in.held[ACT_RUN] = move.y != 0;
    for (int32_t i = 0; i < (int32_t)(seconds * SIM_HZ); i++) {
        const float before_per_s = scene->breath.per_s;
        scene_step(scene, &in);
        CHECK(fabsf(scene->breath.per_s - before_per_s) * USUAL_M < SOFT_MPS);
        CHECK(fabsf(scene->orbit.distance_m - scene->orbit.prev_distance_m) < GLIDE_M);
    }
    return scene->orbit.distance_m;
}

static float press(Scene *scene, Action action) {
    Input in = input_neutral();
    in.pressed[action] = true;
    scene_step(scene, &in);
    return scene->orbit.distance_m;
}
