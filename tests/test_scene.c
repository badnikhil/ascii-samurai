#include "check.h"

#include "scene.h"
#include "settings.h"

#define SCRIPT_STEPS 300
#define EAST_LEG_M 12.0f /* the script walks east for 4 s at 3 m/s ... */
#define NORTH_LEG_M 6.0f /* ... then runs north at 6 m/s; step 300 is 1 s into that leg */
#define POSITION_TOLERANCE_M 0.01f
#define DRAW_ALPHA 0.5f
#define CELLS_PER_METRE 16.0f

typedef struct {
    Settings settings;
    Scene scene;
    ViewOut out;
} ScriptedRun;

static bool scripted_run_setup(ScriptedRun *fixture);
static void scripted_run_teardown(ScriptedRun *fixture);
static void run_script(Scene *scene, int32_t steps);
static uint32_t grids_hash_after_the_script(ScriptedRun *run, ViewKind view);
static void press(Scene *scene, Action action);

FIXTURE(ScriptedRun, scripted_run_setup, scripted_run_teardown)

TEST_F(ScriptedRun, scripted_marker_walks_east_then_runs_north) {
    Scene *scene = &fixture->scene;
    Vec3 start = scene->world.ents[scene->marker].pos;
    run_script(scene, SCRIPT_STEPS);
    Vec3 end = scene->world.ents[scene->marker].pos;
    CHECK_NEAR(end.x - start.x, EAST_LEG_M, POSITION_TOLERANCE_M);
    CHECK_NEAR(end.y - start.y, NORTH_LEG_M, POSITION_TOLERANCE_M);
    CHECK(end.z >= terrain_height(&scene->world.terrain, end.x, end.y));
    CHECK_INT(scene->world.step, SCRIPT_STEPS);
}

/* The golden hashes pin the whole picture of the scripted run, in both builds. A change
 * here means the output changed: decide whether that was meant before `make golden`. */
TEST_F(ScriptedRun, topdown_grids_match_the_golden_hash) {
    CHECK_GOLDEN("topdown_after_300_steps", grids_hash_after_the_script(fixture, VIEW_TOPDOWN));
}

TEST_F(ScriptedRun, side_grids_match_the_golden_hash) {
    CHECK_GOLDEN("side_after_300_steps", grids_hash_after_the_script(fixture, VIEW_SIDE));
}

TEST_F(ScriptedRun, same_script_twice_gives_the_same_grids) {
    for (int32_t view = 0; view < VIEW_KIND_COUNT; view++) {
        uint32_t first = grids_hash_after_the_script(fixture, (ViewKind)view);
        uint32_t second = grids_hash_after_the_script(fixture, (ViewKind)view);
        CHECK_INT(second, first);
    }
}

/* from the default: wide first, then close, then back */
TEST(zoom_key_cycles_default_wide_close) {
    Scene scene;
    scene_init(&scene, 1, VIEW_TOPDOWN, CELLS_PER_METRE);
    CHECK_NEAR(scene.camera.cells_per_metre, CELLS_PER_METRE, 0.0);
    press(&scene, ACT_ZOOM);
    CHECK_NEAR(scene.camera.cells_per_metre, CELLS_PER_METRE / 2, 0.0);
    press(&scene, ACT_ZOOM);
    CHECK_NEAR(scene.camera.cells_per_metre, 2 * CELLS_PER_METRE, 0.0);
    press(&scene, ACT_ZOOM);
    CHECK_NEAR(scene.camera.cells_per_metre, CELLS_PER_METRE, 0.0);
}

TEST(view_key_switches_to_the_other_view_and_back) {
    Scene scene;
    scene_init(&scene, 1, VIEW_TOPDOWN, CELLS_PER_METRE);
    press(&scene, ACT_VIEW);
    CHECK_INT(scene.view, VIEW_SIDE);
    press(&scene, ACT_VIEW);
    CHECK_INT(scene.view, VIEW_TOPDOWN);
}

TEST(primary_key_makes_the_grounded_marker_jump) {
    Scene scene;
    scene_init(&scene, 1, VIEW_TOPDOWN, CELLS_PER_METRE);
    scene_step(&scene);
    press(&scene, ACT_PRIMARY);
    CHECK_NEAR(scene.world.ents[scene.marker].vel.z, JUMP_MPS, 0.0);
}

TEST(script_presses_no_key_but_the_jump) {
    Input input = { 0 };
    int32_t other_presses = 0;
    for (uint32_t step = 0; step < 4 * SCRIPT_STEPS; step++) {
        scene_script(&input, step);
        for (int32_t action = 0; action < ACT_COUNT; action++) {
            other_presses += action != ACT_PRIMARY && input.pressed[action];
        }
    }
    CHECK_INT(other_presses, 0);
}

static bool scripted_run_setup(ScriptedRun *fixture) {
    Settings *settings = &fixture->settings;
    settings_defaults(settings); /* never settings.cfg: that file is the owner's */
    scene_init(&fixture->scene, settings->seed, settings->view, settings->cells_per_metre);
    return view_out_init(&fixture->out, settings->fb_w / settings->cell_w,
                         settings->fb_h / settings->cell_h);
}

static void scripted_run_teardown(ScriptedRun *fixture) {
    view_out_free(&fixture->out);
}

static void run_script(Scene *scene, int32_t steps) {
    Input input = { 0 };
    for (int32_t i = 0; i < steps; i++) {
        scene_script(&input, scene->world.step);
        scene_apply_input(scene, &input);
        scene_step(scene);
    }
}

/* a fresh scene each time, so the result depends on the seed and the script alone */
static uint32_t grids_hash_after_the_script(ScriptedRun *run, ViewKind view) {
    const Settings *settings = &run->settings;
    scene_init(&run->scene, settings->seed, view, settings->cells_per_metre);
    run_script(&run->scene, SCRIPT_STEPS);
    scene_draw(&run->scene, DRAW_ALPHA, &run->out);
    return grid_hash(&run->out.world) ^ (grid_hash(&run->out.fine) * 31u);
}

static void press(Scene *scene, Action action) {
    Input input = { 0 };
    input.pressed[action] = true;
    scene_apply_input(scene, &input);
}

/* after Z the setting and the picture differ; a new setting shows exactly what it says */
TEST(new_zoom_setting_is_shown_as_chosen) {
    Scene scene;
    scene_init(&scene, 1, VIEW_TOPDOWN, CELLS_PER_METRE);
    press(&scene, ACT_ZOOM);
    scene_set_display(&scene, VIEW_SIDE, CELLS_PER_METRE); /* only the view is new: Z holds */
    CHECK_INT(scene.view, VIEW_SIDE);
    CHECK_NEAR(scene.camera.cells_per_metre, CELLS_PER_METRE / 2, 0.0);
    scene_set_display(&scene, VIEW_SIDE, 20.0f);
    CHECK_NEAR(scene.camera.cells_per_metre, 20.0f, 0.0);
    press(&scene, ACT_ZOOM);
    CHECK_NEAR(scene.camera.cells_per_metre, 10.0f, 0.0);
}
