#include "check.h"

#include <math.h>

#include "scene.h"
#include "settings.h"

#define SCRIPT_STEPS 300
/* The script walks east for 4 s at 1.35 m/s, less the 0.3 m of setting out and a third or so on the
 * foot of the hill, then runs north; step 300 is 1 s into that leg. */
#define EAST_LEG_M 3.3f
#define NORTH_LEG_M 2.0f
#define POSITION_TOLERANCE_M 0.4f
#define DRAW_ALPHA 0.5f
#define CELLS_PER_METRE 16.0f
#define HILL_X_M 64.0f
#define HILL_Y_M 64.0f
#define HILL_HEIGHT_M 2.5f
#define FAR_FROM_THE_HILL_M 10.0f

static const SceneConfig TEST_CONFIG = { .sim = { .seed = 1 }, .cells_per_metre = CELLS_PER_METRE };

typedef struct {
    Settings settings;
    Scene scene;
    ViewOut out;
} ScriptedRun;

static bool scripted_run_setup(ScriptedRun *fixture);
static void scripted_run_teardown(ScriptedRun *fixture);
static void run_script(Scene *scene, int32_t steps);
static uint32_t grids_hash_after_the_script(ScriptedRun *run, ViewKind view);
static SceneConfig config_of(const Settings *settings, ViewKind view);
static CellPos only_block(const Grid *grid);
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

/* what is drawn before the first step, at any alpha */
TEST(new_scene_shows_the_hero_and_the_camera_at_rest_at_its_first_place) {
    Scene scene;
    REQUIRE(scene_init(&scene, &TEST_CONFIG));
    const Entity *marker = &scene.sim.world.ents[scene.marker];
    CHECK_NEAR(marker->pos.x, 48.0, 0.0);
    CHECK_NEAR(marker->prev.x, 48.0, 0.0);
    CHECK_NEAR(marker->prev.y, 64.0, 0.0);
    CHECK_NEAR(scene.camera.prev.ground_m, marker->pos.z, 0.0);
    CHECK_NEAR(scene.camera.prev.cells_per_metre, CELLS_PER_METRE, 0.0);
    scene_shutdown(&scene);
}

/* step 300 is on the northward leg: the marker is 5 cm further north than one step before */
TEST_F(ScriptedRun, side_section_is_cut_where_the_marker_is_between_two_steps) {
    Scene *scene = &fixture->scene;
    scene->view = VIEW_SIDE;
    run_script(scene, SCRIPT_STEPS);
    scene_draw(scene, 0.5f, &fixture->out);
    const Entity *marker = &scene->sim.world.ents[scene->marker];
    const Grid *world = &fixture->out.world;
    float bottom_row_depth_m = world->depth_m[world->cols * world->rows - 1];
    CHECK(marker->pos.y - marker->prev.y > 0.04f);
    CHECK_NEAR(bottom_row_depth_m, (marker->prev.y + marker->pos.y) / 2, 1e-4);
}

/* from the default: wide first, then close, then back */
TEST(zoom_key_cycles_default_wide_close) {
    Scene scene;
    REQUIRE(scene_init(&scene, &TEST_CONFIG));
    CHECK_NEAR(scene.camera.cells_per_metre, CELLS_PER_METRE, 0.0);
    press(&scene, ACT_ZOOM);
    CHECK_NEAR(scene.camera.cells_per_metre, CELLS_PER_METRE / 2, 0.0);
    press(&scene, ACT_ZOOM);
    CHECK_NEAR(scene.camera.cells_per_metre, 2 * CELLS_PER_METRE, 0.0);
    press(&scene, ACT_ZOOM);
    CHECK_NEAR(scene.camera.cells_per_metre, CELLS_PER_METRE, 0.0);
    scene_shutdown(&scene);
}

TEST(view_key_goes_through_all_three_views) {
    Scene scene;
    REQUIRE(scene_init(&scene, &TEST_CONFIG));
    press(&scene, ACT_VIEW);
    CHECK_INT(scene.view, VIEW_SIDE);
    press(&scene, ACT_VIEW);
    CHECK_INT(scene.view, VIEW_WORLD);
    press(&scene, ACT_VIEW);
    CHECK_INT(scene.view, VIEW_TOPDOWN);
    scene_shutdown(&scene);
}

/* the map shows the whole ground whatever the view and the zoom, and closing it brings both back */
TEST(card_without_the_world_view_shows_the_other_two) {
    Scene scene;
    SceneConfig config = TEST_CONFIG;
    config.view = VIEW_WORLD;
    REQUIRE(scene_init(&scene, &config));
    CHECK(scene_is_world_view(&scene));
    scene_give_up_world_view(&scene);
    static const ViewKind SHOWN[] = { VIEW_SIDE, VIEW_TOPDOWN, VIEW_SIDE };
    CHECK_INT(scene.view, VIEW_TOPDOWN);
    for (int32_t i = 0; i < 3; i++) {
        press(&scene, ACT_VIEW);
        CHECK_INT(scene.view, SHOWN[i]);
    }
    scene_set_display(&scene, VIEW_WORLD, CELLS_PER_METRE); /* the menu asks for it */
    CHECK_INT(scene.view, VIEW_TOPDOWN);
    scene_shutdown(&scene);
}

/* for the ears: what is on the right of the picture is heard on the right */
TEST(right_of_the_screen_turns_with_the_world_views_camera) {
    Scene scene;
    REQUIRE(scene_init(&scene, &TEST_CONFIG));
    scene.orbit.yaw_rad = 0; /* from the west, looking east: right is south */
    CHECK_NEAR(scene_screen_right(&scene).x, 1, 1e-6);
    scene.view = VIEW_WORLD;
    CHECK_NEAR(scene_screen_right(&scene).x, 0, 1e-6);
    CHECK_NEAR(scene_screen_right(&scene).y, -1, 1e-6);
    scene_shutdown(&scene);
}

TEST_F(ScriptedRun, map_key_shows_the_whole_ground_and_back) {
    Scene *scene = &fixture->scene;
    ViewOut *out = &fixture->out;
    scene->view = VIEW_SIDE;
    for (int32_t i = 0; i < 5 * SIM_HZ; i++) { /* she and the camera come to rest */
        scene_step(scene, &(Input){ 0 });
    }
    scene_draw(scene, 1, out);
    uint32_t before = grid_hash(&out->world);
    press(scene, ACT_MAP);
    scene_draw(scene, 1, out);
    CHECK(grid_hash(&out->world) != before);
    /* level ground: the first and the last row show its north and its south edge, 126 m apart */
    float shown_m = out->world.depth_m[0] - out->world.depth_m[out->world.cols * (90 - 1)];
    CHECK_NEAR(shown_m, 126, 2);
    press(scene, ACT_MAP);
    scene_draw(scene, 1, out);
    CHECK_INT(grid_hash(&out->world), before);
}

TEST(on_the_island_she_starts_at_home_on_dry_ground_and_can_walk) {
    Scene scene;
    const SceneConfig config = { scene_find("island"), { .seed = 7 }, VIEW_TOPDOWN, 16 };
    REQUIRE(scene_init(&scene, &config));
    const Entity *marker = &scene.sim.world.ents[scene.marker];
    const Terrain *terrain = &scene.sim.terrain;
    CHECK_NEAR(marker->pos.x, ISLAND_HOME_X_M, 0.0);
    CHECK_NEAR(marker->pos.y, ISLAND_HOME_Y_M, 0.0);
    CHECK(marker->pos.z > terrain->sea_level_m + 1);
    CHECK(!sim_atmosphere(&scene.sim)->is_held); /* the island has weather */
    const Input north = { .move = { 0, 1 }, .aim = { 0, 1 } };
    const int32_t seconds = test_part(60);
    for (int32_t i = 0; i < seconds * SIM_HZ; i++) {
        scene_step(&scene, &north);
    }
    /* at 1.35 m/s, less on every rise */
    const float way_m = marker->pos.y - ISLAND_HOME_Y_M;
    CHECK(way_m > 1.0f * (float)seconds && way_m < 1.42f * (float)seconds);
    CHECK(marker->pos.z >= terrain_height(terrain, marker->pos.x, marker->pos.y));
    CHECK(marker->pos.z < terrain_height(terrain, marker->pos.x, marker->pos.y) + 0.5f);
    scene_shutdown(&scene);
}

/* the home of this island lies in the bed of a river */
TEST(on_an_island_with_a_wet_home_she_starts_beside_the_water) {
    Scene scene;
    const SceneConfig config = { scene_find("island"), { .seed = 9 }, VIEW_TOPDOWN, 16 };
    REQUIRE(scene_init(&scene, &config));
    const Biomes *biomes = &scene.sim.biomes;
    const Vec3 her = scene.sim.world.ents[scene.marker].pos;
    CHECK_INT(biomes_at(biomes, ISLAND_HOME_X_M, ISLAND_HOME_Y_M), BIOME_RIVER);
    CHECK(biomes_at(biomes, her.x, her.y) != BIOME_RIVER);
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
    REQUIRE(scene_init(&scene, &TEST_CONFIG));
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

/* the light of noon and no shadows, from whichever view and at whatever hour it is opened */
TEST(the_map_is_as_easy_to_read_at_midnight_as_at_noon) {
    Scene scene;
    REQUIRE(scene_init(&scene, &(SceneConfig){ NULL, { .seed = 1 }, VIEW_TOPDOWN, 16.0f }));
    ViewOut out;
    REQUIRE(view_out_init(&out, 320, 90));
    scene_start_at(&scene, 172, 12 * CLOCK_HOUR_S);
    const GlrGrade from_above = scene_grade(&scene, NIGHT_DARK);
    for (int32_t hour = 0; hour < 24; hour += 6) {
        scene_start_at(&scene, 172, hour * CLOCK_HOUR_S);
        scene.view = hour % 12 == 0 ? VIEW_SIDE : VIEW_TOPDOWN;
        scene.map = true;
        const GlrGrade map = scene_grade(&scene, NIGHT_DARK);
        CHECK_REL(map.light.g, from_above.light.g, 0.03);
        CHECK_REL(map.air.g, from_above.air.g, 0.03);
        CHECK_NEAR(map.colour, 1, 0);
        scene_draw(&scene, 1, &out);
        CHECK(!out.shadows.on);
        scene.map = false;
        scene_draw(&scene, 1, &out);
        CHECK(out.shadows.on || hour == 0);
    }
    view_out_free(&out);
    scene_shutdown(&scene);
}

/* Level ground 126 m deep on 90 rows. The block is where she is at any moment, the frame round it
 * half of the time; at the very edge the rest of it is left out. */
TEST(a_blinking_mark_shows_on_the_map_where_she_is) {
    Scene scene;
    REQUIRE(scene_init(&scene, &(SceneConfig){ scene_find("flat"), { .seed = 1 }, VIEW_SIDE, 16 }));
    ViewOut out;
    REQUIRE(view_out_init(&out, 320, 90));
    scene.map = true;
    static const Vec2 PLACES[] = { { 40, 90 }, { 100, 21 }, { 64, 1.5f } };
    for (int32_t i = 0; i < 3; i++) {
        sim_place_hero(&scene.sim, PLACES[i]);
        const float middle_m = scene.sim.terrain.last_x_m / 2, cpm = 180 / (2 * middle_m);
        int32_t framed = 0;
        for (int32_t step = 0; step < SIM_HZ; step++) {
            scene.sim.clock.step = (uint32_t)step;
            scene_draw(&scene, 1, &out);
            const CellPos at = only_block(&out.world);
            CHECK_NEAR((float)at.col + 0.5f, 160 + (PLACES[i].x - middle_m) * cpm, 1);
            CHECK_NEAR((float)at.row + 0.5f, 45 - (PLACES[i].y - middle_m) * cpm / 2, 1);
            const int32_t index = at.col + at.row * out.world.cols;
            const Cell *her = &out.world.cells[index];
            CHECK(her->r > 200 && her->g < 100);
            CHECK(out.world.flags[index] & CELL_EMISSIVE);
            framed += her[2].glyph == GLYPH_BOX_V && her[-2].glyph == GLYPH_BOX_V &&
                      her[-2 - out.world.cols].glyph == GLYPH_BOX_TL;
        }
        CHECK_INT(framed, SIM_HZ / 2);
    }
    scene.map = false;
    scene_draw(&scene, 1, &out);
    CHECK_INT(only_block(&out.world).col, -1);
    view_out_free(&out);
    scene_shutdown(&scene);
}

/* column -1 if there is none, or more than one */
static CellPos only_block(const Grid *grid) {
    CellPos at = { -1, -1 };
    for (int32_t i = 0; i < grid->cols * grid->rows; i++) {
        if (grid->cells[i].glyph == GLYPH_BLOCK_8) {
            if (at.row >= 0) {
                return (CellPos){ -1, -1 };
            }
            at = (CellPos){ i % grid->cols, i / grid->cols };
        }
    }
    return at;
}

/* the start is no change of light; an hour that jumps in play is one, and the eye then follows */
TEST(eye_starts_used_to_the_light_and_follows_it_in_play) {
    Scene scene;
    REQUIRE(scene_init(&scene, &TEST_CONFIG));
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
        scene_at(0)->script(&input, step);
        for (int32_t action = 0; action < ACT_COUNT; action++) {
            other_presses += action != ACT_JUMP && input.pressed[action];
        }
    }
    CHECK_INT(other_presses, 0);
}

static bool scripted_run_setup(ScriptedRun *fixture) {
    Settings *settings = &fixture->settings;
    settings_defaults(settings); /* never settings.cfg: that file is the owner's */
    SceneConfig config = config_of(settings, settings->view);
    return scene_init(&fixture->scene, &config) &&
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
        scene_script(scene, &input);
        scene_step(scene, &input);
    }
}

/* a fresh scene each time, so the result depends on the seed and the script alone */
static uint32_t grids_hash_after_the_script(ScriptedRun *run, ViewKind view) {
    const Settings *settings = &run->settings;
    SceneConfig config = config_of(settings, view);
    scene_shutdown(&run->scene);
    if (!CHECK(scene_init(&run->scene, &config))) {
        return 0;
    }
    run_script(&run->scene, SCRIPT_STEPS);
    scene_draw(&run->scene, DRAW_ALPHA, &run->out);
    return view_out_hash(&run->out);
}

static SceneConfig config_of(const Settings *settings, ViewKind view) {
    return (SceneConfig){ NULL, { .seed = settings->seed }, view, settings->cells_per_metre };
}

static void press(Scene *scene, Action action) {
    Input input = { 0 };
    input.pressed[action] = true;
    scene_step(scene, &input);
}

TEST(new_zoom_is_shown_as_chosen_and_z_starts_from_it) {
    Scene scene;
    REQUIRE(scene_init(&scene, &TEST_CONFIG));
    press(&scene, ACT_ZOOM);
    scene_set_display(&scene, VIEW_SIDE, CELLS_PER_METRE / 2); /* only the view is new */
    CHECK_INT(scene.view, VIEW_SIDE);
    CHECK_NEAR(scene.camera.cells_per_metre, CELLS_PER_METRE / 2, 0.0);
    CHECK_INT(scene.zoom, 1); /* Z keeps its stage */
    scene_step(&scene, &(Input){ 0 });
    CHECK_NEAR(scene.camera.now.lift, 0.0, 0.0); /* V glides to the new view, the menu does not */
    scene_set_display(&scene, VIEW_SIDE, 20.0f);
    CHECK_NEAR(scene.camera.cells_per_metre, 20.0f, 0.0);
    press(&scene, ACT_ZOOM);
    CHECK_NEAR(scene.camera.cells_per_metre, 10.0f, 0.0);
    scene_shutdown(&scene);
}

TEST(she_starts_at_a_place_of_the_island_and_nowhere_else) {
    static Scene scene;
    SceneConfig config = TEST_CONFIG;
    config.def = scene_find("island");
    REQUIRE(scene_init(&scene, &config));
    const Vec2 pond_m = sim_land(&scene.sim).biomes->places[PLACE_POND].at_m;
    CHECK(scene_go_to(&scene, PLACE_POND, (Vec2){ 17, -2 }));
    const Vec3 her = scene.sim.world.ents[scene.marker].pos;
    CHECK_NEAR(her.x, pond_m.x + 17, 1e-3f);
    CHECK_NEAR(her.y, pond_m.y - 2, 1e-3f);
    if (scene.sim.waterfall.is_there) { /* on its shore, and the camera has stepped back */
        const Vec2 shore_m = waterfall_shore(&scene.sim.waterfall);
        CHECK(scene_go_to_fall(&scene, (Vec2){ 0, 0 }));
        CHECK_NEAR(scene.sim.world.ents[scene.marker].pos.x, shore_m.x, 1e-3f);
        CHECK(scene.orbit.distance_m > 30);
    }
    scene_shutdown(&scene);
    config.def = scene_find("flat");
    REQUIRE(scene_init(&scene, &config));
    CHECK(!scene_go_to(&scene, PLACE_POND, (Vec2){ 0, 0 }));
    CHECK(!scene_go_to_fall(&scene, (Vec2){ 0, 0 }));
    scene_shutdown(&scene);
}
