#include "check.h"

#include <math.h>

#include "scene.h"
#include "settings.h"

#define SCRIPT_STEPS 300
#define EAST_LEG_M 12.0f /* the script walks east for 4 s at 3 m/s ... */
#define NORTH_LEG_M 6.0f /* ... then runs north at 6 m/s; step 300 is 1 s into that leg */
#define POSITION_TOLERANCE_M 0.01f
#define DRAW_ALPHA 0.5f
#define CELLS_PER_METRE 16.0f
#define HILL_X_M 64.0f
#define HILL_Y_M 64.0f
#define HILL_HEIGHT_M 2.5f
#define FAR_FROM_THE_HILL_M 10.0f

static const SimConfig TEST_CONFIG = { .seed = 1 };

typedef struct {
    Settings settings;
    Scene scene;
    ViewOut out;
} ScriptedRun;

static bool scripted_run_setup(ScriptedRun *fixture);
static void scripted_run_teardown(ScriptedRun *fixture);
static void run_script(Scene *scene, int32_t steps);
static uint32_t grids_hash_after_the_script(ScriptedRun *run, ViewKind view);
static void check_ground_debug_is_drawn_only_when_shown(ScriptedRun *run, ViewKind view);
static int32_t trail_cells(const Grid *grid);
static SimConfig config_of(const Settings *settings);
static void press(Scene *scene, Action action);

FIXTURE(ScriptedRun, scripted_run_setup, scripted_run_teardown)

TEST_F(ScriptedRun, scripted_marker_walks_east_then_runs_north) {
    Scene *scene = &fixture->scene;
    Vec3 start = scene->sim.world.ents[scene->marker].pos;
    run_script(scene, SCRIPT_STEPS);
    Vec3 end = scene->sim.world.ents[scene->marker].pos;
    CHECK_NEAR(end.x - start.x, EAST_LEG_M, POSITION_TOLERANCE_M);
    CHECK_NEAR(end.y - start.y, NORTH_LEG_M, POSITION_TOLERANCE_M);
    CHECK(end.z >= terrain_height(&scene->sim.terrain, end.x, end.y));
    CHECK_INT(sim_step_count(&scene->sim), SCRIPT_STEPS);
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

TEST_F(ScriptedRun, topdown_draws_the_ground_debug_layer_only_when_shown) {
    check_ground_debug_is_drawn_only_when_shown(fixture, VIEW_TOPDOWN);
}

TEST_F(ScriptedRun, side_draws_the_ground_debug_layer_only_when_shown) {
    check_ground_debug_is_drawn_only_when_shown(fixture, VIEW_SIDE);
}

/* the marker is at (48, 64) on step 0 and leaves its trail also while the layer is hidden */
TEST_F(ScriptedRun, trail_fades_with_the_calendar_from_the_step_that_left_it) {
    run_script(&fixture->scene, SCRIPT_STEPS);
    const GroundDebug *debug = &fixture->scene.ground_debug;
    /* the first cell was last under the 0.5 m disc after about 0.5 m, 10 steps, of walking */
    const float left = debug->stain[ground_index_at(debug->grid, (Vec2){ 47.8f, 64.1f })];
    CHECK_NEAR(left, exp(-(SCRIPT_STEPS - 5) / 1200.0), 0.01);
}

/* step 300 is on the northward leg: the marker is 0.1 m further north than one step before */
TEST_F(ScriptedRun, side_section_is_cut_where_the_marker_is_between_two_steps) {
    Scene *scene = &fixture->scene;
    scene->view = VIEW_SIDE;
    run_script(scene, SCRIPT_STEPS);
    scene_draw(scene, 0.5f, &fixture->out);
    const Entity *marker = &scene->sim.world.ents[scene->marker];
    const Grid *world = &fixture->out.world;
    float bottom_row_depth_m = world->depth_m[world->cols * world->rows - 1];
    CHECK(marker->pos.y - marker->prev.y > 0.09f);
    CHECK_NEAR(bottom_row_depth_m, (marker->prev.y + marker->pos.y) / 2, 1e-4);
}

/* from the default: wide first, then close, then back */
TEST(zoom_key_cycles_default_wide_close) {
    Scene scene;
    REQUIRE(scene_init(&scene, &TEST_CONFIG, VIEW_TOPDOWN, CELLS_PER_METRE));
    CHECK_NEAR(scene.camera.cells_per_metre, CELLS_PER_METRE, 0.0);
    press(&scene, ACT_ZOOM);
    CHECK_NEAR(scene.camera.cells_per_metre, CELLS_PER_METRE / 2, 0.0);
    press(&scene, ACT_ZOOM);
    CHECK_NEAR(scene.camera.cells_per_metre, 2 * CELLS_PER_METRE, 0.0);
    press(&scene, ACT_ZOOM);
    CHECK_NEAR(scene.camera.cells_per_metre, CELLS_PER_METRE, 0.0);
    scene_shutdown(&scene);
}

TEST(view_key_switches_to_the_other_view_and_back) {
    Scene scene;
    REQUIRE(scene_init(&scene, &TEST_CONFIG, VIEW_TOPDOWN, CELLS_PER_METRE));
    press(&scene, ACT_VIEW);
    CHECK_INT(scene.view, VIEW_SIDE);
    press(&scene, ACT_VIEW);
    CHECK_INT(scene.view, VIEW_TOPDOWN);
    scene_shutdown(&scene);
}

TEST(jump_key_makes_the_grounded_marker_jump) {
    Scene scene;
    REQUIRE(scene_init(&scene, &TEST_CONFIG, VIEW_TOPDOWN, CELLS_PER_METRE));
    scene_step(&scene, &(Input){ 0 });
    press(&scene, ACT_JUMP);
    CHECK_NEAR(scene.sim.world.ents[scene.marker].vel.z, JUMP_MPS - GRAVITY_MPS2 * SIM_DT_S, 1e-6);
    scene_shutdown(&scene);
}

TEST_F(ScriptedRun, scene_raises_one_hill_on_level_ground) {
    const Terrain *terrain = &fixture->scene.sim.terrain;
    CHECK_NEAR(terrain_height(terrain, HILL_X_M, HILL_Y_M), HILL_HEIGHT_M, 1e-4);
    CHECK_NEAR(terrain_height(terrain, FAR_FROM_THE_HILL_M, FAR_FROM_THE_HILL_M), 0.0, 1e-3);
}

/* bright from the first frame on, and the scene's own view and the setting count */
TEST(grade_is_the_scenes_light_as_its_eye_sees_it) {
    Scene scene;
    REQUIRE(scene_init(&scene, &TEST_CONFIG, VIEW_TOPDOWN, CELLS_PER_METRE));
    const GlrGrade morning = scene_grade(&scene, NIGHT_DARK);
    CHECK_NEAR(rgbf_luminance(morning.light), 6.8f, 0.2f); /* 06:00, 18 klux, adapted */
    CHECK_NEAR(morning.air.b, morning.matter.b, 0.0);
    scene.view = VIEW_SIDE;
    CHECK(scene_grade(&scene, NIGHT_DARK).air.b > 1.5f * morning.air.b);
    scene_start_at(&scene, 172, 0);
    const float dark = rgbf_luminance(scene_grade(&scene, NIGHT_DARK).light);
    CHECK_NEAR(dark, 0.5f, 0.02f);
    CHECK_NEAR(rgbf_luminance(scene_grade(&scene, NIGHT_READABLE).light), 2, 1e-3f);
    scene_shutdown(&scene);
}

/* the start is no change of light; an hour that jumps in play is one, and the eye then follows */
TEST(eye_starts_used_to_the_light_and_follows_it_in_play) {
    Scene scene;
    REQUIRE(scene_init(&scene, &TEST_CONFIG, VIEW_TOPDOWN, CELLS_PER_METRE));
    scene_start_at(&scene, 172, 0);
    CHECK_NEAR(scene.eye.adapted_ln_lux, eye_used_to(sim_sky(&scene.sim)).adapted_ln_lux, 1e-6f);
    sim_set_calendar(&scene.sim, 172, 12 * CLOCK_HOUR_S);
    const float at_noon = eye_used_to(sim_sky(&scene.sim)).adapted_ln_lux;
    CHECK(at_noon - scene.eye.adapted_ln_lux > 15);
    run_script(&scene, 2 * SIM_HZ);
    CHECK_NEAR(scene.eye.adapted_ln_lux, at_noon, 0.1f);
    scene_shutdown(&scene);
}

TEST(script_presses_no_key_but_the_jump) {
    Input input = { 0 };
    int32_t other_presses = 0;
    for (uint32_t step = 0; step < 4 * SCRIPT_STEPS; step++) {
        scene_script(&input, step);
        for (int32_t action = 0; action < ACT_COUNT; action++) {
            other_presses += action != ACT_JUMP && input.pressed[action];
        }
    }
    CHECK_INT(other_presses, 0);
}

static bool scripted_run_setup(ScriptedRun *fixture) {
    Settings *settings = &fixture->settings;
    settings_defaults(settings); /* never settings.cfg: that file is the owner's */
    SimConfig config = config_of(settings);
    return scene_init(&fixture->scene, &config, settings->view, settings->cells_per_metre) &&
           view_out_init(&fixture->out, settings->fb_w / settings->cell_w,
                         settings->fb_h / settings->cell_h);
}

static void scripted_run_teardown(ScriptedRun *fixture) {
    view_out_free(&fixture->out);
    scene_shutdown(&fixture->scene);
}

static void run_script(Scene *scene, int32_t steps) {
    Input input = { 0 };
    for (int32_t i = 0; i < steps; i++) {
        scene_script(&input, sim_step_count(&scene->sim));
        scene_step(scene, &input);
    }
}

/* a fresh scene each time, so the result depends on the seed and the script alone */
static uint32_t grids_hash_after_the_script(ScriptedRun *run, ViewKind view) {
    const Settings *settings = &run->settings;
    SimConfig config = config_of(settings);
    scene_shutdown(&run->scene);
    if (!CHECK(scene_init(&run->scene, &config, view, settings->cells_per_metre))) {
        return 0;
    }
    run_script(&run->scene, SCRIPT_STEPS);
    scene_draw(&run->scene, DRAW_ALPHA, &run->out);
    return grid_hash(&run->out.world) ^ (grid_hash(&run->out.fine) * 31u);
}

static void check_ground_debug_is_drawn_only_when_shown(ScriptedRun *run, ViewKind view) {
    run_script(&run->scene, 10);
    run->scene.view = view;
    scene_draw(&run->scene, DRAW_ALPHA, &run->out);
    CHECK_INT(trail_cells(&run->out.world), 0);
    run->scene.show_ground_debug = true;
    scene_draw(&run->scene, DRAW_ALPHA, &run->out);
    CHECK(trail_cells(&run->out.world) > 0);
}

static int32_t trail_cells(const Grid *grid) {
    const uint8_t fresh = cell_of('@', (Rgb){ 0 }).glyph;
    int32_t count = 0;
    for (int32_t i = 0; i < grid->cols * grid->rows; i++) {
        count += grid->cells[i].glyph == fresh;
    }
    return count;
}

static SimConfig config_of(const Settings *settings) {
    return (SimConfig){ .seed = settings->seed };
}

static void press(Scene *scene, Action action) {
    Input input = { 0 };
    input.pressed[action] = true;
    scene_step(scene, &input);
}

/* after Z the setting and the picture differ; a new setting shows exactly what it says */
TEST(new_zoom_setting_is_shown_as_chosen) {
    Scene scene;
    REQUIRE(scene_init(&scene, &TEST_CONFIG, VIEW_TOPDOWN, CELLS_PER_METRE));
    press(&scene, ACT_ZOOM);
    scene_set_display(&scene, VIEW_SIDE, CELLS_PER_METRE); /* only the view is new: Z holds */
    CHECK_INT(scene.view, VIEW_SIDE);
    CHECK_NEAR(scene.camera.cells_per_metre, CELLS_PER_METRE / 2, 0.0);
    scene_set_display(&scene, VIEW_SIDE, 20.0f);
    CHECK_NEAR(scene.camera.cells_per_metre, 20.0f, 0.0);
    press(&scene, ACT_ZOOM);
    CHECK_NEAR(scene.camera.cells_per_metre, 10.0f, 0.0);
    scene_shutdown(&scene);
}

TEST(wind_speed_key_steps_through_held_speeds_and_lets_go) {
    Scene scene;
    REQUIRE(scene_init(&scene, &TEST_CONFIG, VIEW_TOPDOWN, CELLS_PER_METRE));
    const WindField *wind = &scene.sim.wind;
    const float speeds_mps[] = { 2, 6, 11, 17 };
    Vec2 heading = vec2_norm(wind->mean_mps);
    for (int32_t i = 0; i < 4; i++) {
        press(&scene, ACT_DEBUG_WIND_SPEED);
        CHECK(wind->mean_is_held);
        CHECK_NEAR(vec2_dot(wind->mean_mps, heading), speeds_mps[i], 1e-3);
    }
    press(&scene, ACT_DEBUG_WIND_SPEED);
    CHECK(!wind->mean_is_held);
    scene_shutdown(&scene);
}

TEST(wind_speed_key_wakes_a_dead_calm) {
    Scene scene;
    REQUIRE(scene_init(&scene, &TEST_CONFIG, VIEW_TOPDOWN, CELLS_PER_METRE));
    wind_set_mean(&scene.sim.wind, (Vec2){ 0, 0 });
    press(&scene, ACT_DEBUG_WIND_SPEED);
    CHECK_NEAR(vec2_len(scene.sim.wind.mean_mps), 2.0, 1e-6);
    scene_shutdown(&scene);
}
