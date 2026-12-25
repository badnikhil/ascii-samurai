#include <SDL.h>

#include "check.h"

#include "main_fixture.h"

static void start_at_winter_noon(Sim *sim);
static float tone_of_a_landing_hz(App *app, Vec2 at);

/* a day and hour of its own, a gap in the places and in the keys */
static const SceneDef WINTER_NOON = {
    .name = "winter noon",
    .setup = start_at_winter_noon,
    .places = { { "start", { 48, 64 } }, { 0 }, { "pond", { 20, 20 } } },
    .key_names = { NULL, "snow" },
};

FIXTURE(Window, window_setup, window_teardown)

/* not only from the first frame of the window loop, so that stills have it too */
TEST_F(Window, game_starts_with_the_look_ahead_of_the_settings) {
    CHECK_NEAR(fixture->app->scene.camera.look_ahead, 0.10f, 1e-6f);
}

TEST_F(Window, game_starts_with_her_speeds_of_the_settings) {
    App *app = fixture->app;
    app_free(app);
    app->ui.settings.hero_pace = (HeroPace){ 1.8f, 5, 8 };
    REQUIRE(app_init(app));
    CHECK_NEAR(app->scene.sim.hero.pace.walk_mps, 1.8f, 0.0);
    CHECK_NEAR(app->scene.sim.hero.pace.sprint_mps, 8, 0.0);
}

TEST_F(Window, game_starts_with_the_rain_of_the_settings) {
    App *app = fixture->app;
    app_free(app);
    app->ui.settings.rain_pct = 50;
    REQUIRE(app_init(app));
    CHECK_NEAR(sim_atmosphere(&app->scene.sim)->config.rain_share, 0.5f, 0.0);
}

TEST_F(Window, game_starts_in_the_rain_of_its_argument) {
    App *app = fixture->app;
    app_free(app);
    REQUIRE(args_parse_value(&app->args, &app->ui, "--rain", "8"));
    REQUIRE(app_init(app));
    CHECK_NEAR(sim_atmosphere(&app->scene.sim)->rain_rate_mm_h, 8, 0.1);
}

/* in every view: they are solid, she stands on them */
TEST_F(Window, flat_stones_of_the_lane_are_heard_under_her_feet) {
    static char *VIEWS[] = { "world", "topdown" };
    App *app = fixture->app;
    for (int32_t i = 0; i < 2; i++) {
        char *argv[] = { "game", "--scene", "lane", "--view", VIEWS[i] };
        app_free(app);
        REQUIRE(args_parse(&app->args, &app->ui, 5, argv) && app_init(app));
        CHECK_NEAR(tone_of_a_landing_hz(app, (Vec2){ 64 - 7.6f, 64 - 0.9f }), 165, 20);
    }
}

TEST_F(Window, crickets_are_heard_in_a_summer_night) {
    App *app = fixture->app;
    char *argv[] = { "game", "--scene", "meadow", "--start", "230:22.5" };
    app_free(app);
    REQUIRE(args_parse(&app->args, &app->ui, 5, argv) && app_init(app));
    int32_t chirps = 0;
    for (int32_t i = 0; i < 5 * SIM_HZ; i++) {
        app_run_steps(app, 1);
        for (int32_t k = 0; k < app->heard.strike_count; k++) {
            chirps += app->heard.strikes[k].is_choir;
        }
    }
    CHECK(chirps > 5);
}

TEST_F(Window, sound_can_be_switched_off) {
    App *app = fixture->app;
    app->ui.settings.sound = false;
    app_run_steps(app, 1);
    CHECK_NEAR(app->heard.loudness, 0, 0.0);
}

/* What the app has to pass on: the setting to the picture, slow time to the film. */
TEST_F(Window, dimming_follows_its_setting) {
    App *app = fixture->app;
    app->scene.view = VIEW_WORLD;
    app->scene.blow.breath_steps = 25;
    app->ui.settings.blow_dim = false;
    app_draw(app, 1);
    CHECK_NEAR(app->look.blow.dim, 0, 0);
    app->ui.settings.blow_dim = true;
    app_draw(app, 1);
    CHECK(app->look.blow.dim > 0.6f);
}

TEST_F(Window, sound_file_needs_a_headless_run) {
    char *argv[] = { "game", "--wav", "x.wav", "--headless" };
    CHECK(!args_parse(&fixture->app->args, &fixture->app->ui, 3, argv));
    CHECK(args_parse(&fixture->app->args, &fixture->app->ui, 4, argv));
}

/* prints one warning */
TEST(cell_size_without_glyphs_starts_the_game_at_the_default) {
    App *app = new_app();
    REQUIRE(app);
    app->ui.settings.cell_w = 8;
    if (CHECK(app_init(app))) {
        CHECK_INT(app->world_atlas.cw, 6);
        CHECK_INT(app->world_atlas.ch, 12);
        app_free(app);
    }
    app->ui.settings.cell_w = 12;
    app->ui.settings.cell_h = 24;
    if (CHECK(app_init(app))) {
        CHECK_INT(app->world_atlas.cw, 12);
        app_free(app);
    }
    free(app);
}

/* 640 / 12 columns would cut the menu */
TEST(small_picture_gets_the_small_overlay_cells) {
    App *app = new_app();
    REQUIRE(app);
    app->ui.settings.fb_w = 640;
    app->ui.settings.fb_h = 360;
    if (CHECK(app_init(app))) {
        CHECK_INT(app->hud.cols, 640 / 6);
        CHECK_INT(app->hud.rows, 360 / 12);
        app_free(app);
    }
    free(app);
}

TEST(printed_hash_covers_every_grid_of_the_picture_and_the_air) {
    ViewOut out;
    REQUIRE(view_out_init(&out, 4, 4));
    Grid *grids[] = { &out.world, &out.fine, &out.hero, &out.sky };
    uint32_t before = view_out_hash(&out);
    for (int32_t i = 0; i < 4; i++) {
        grid_put(grids[i], (CellPos){ 1, 1 }, cell_of('#', (Rgb){ 9, 9, 9 }));
        CHECK(view_out_hash(&out) != before);
        before = view_out_hash(&out);
    }
    out.air.light[3][4].g = 1; /* no sky in this view yet: nobody sees it */
    CHECK(view_out_hash(&out) == before);
    out.air.horizon = 0.7f;
    before = view_out_hash(&out);
    out.air.light[3][4].g = 2;
    CHECK(view_out_hash(&out) != before);
    before = view_out_hash(&out);
    out.air.patches[1][2].b = 1;
    CHECK(view_out_hash(&out) != before);
    before = view_out_hash(&out);
    out.air.patch_at[SKY_PATCH_MOON].x = 1;
    CHECK(view_out_hash(&out) != before);
    before = view_out_hash(&out);
    out.air.far_land[7].r = 0.5f;
    CHECK(view_out_hash(&out) != before);
    before = view_out_hash(&out);
    out.air.horizon = 0.6f;
    CHECK(view_out_hash(&out) != before);
    before = view_out_hash(&out);
    out.air.grain = 0.5f;
    CHECK(view_out_hash(&out) != before);
    before = view_out_hash(&out);
    out.air.sea = true;
    CHECK(view_out_hash(&out) != before);
    view_out_free(&out);
}

TEST_F(Window, frame_is_lit_by_the_scenes_light_and_the_night_setting) {
    App *app = fixture->app;
    CHECK(args_parse_value(&app->args, &app->ui, "--start", "172:0"));
    app_free(app);
    REQUIRE(app_init(app));
    CHECK_INT(sim_clock(&app->scene.sim)->day_of_year, 172);
    CHECK_NEAR(clock_hour(sim_clock(&app->scene.sim)), 0, 1e-6f);
    const GlrFrame dark = app_frame(app);
    CHECK(dark.lit);
    CHECK_NEAR(rgbf_luminance(dark.grade.light), 0.5f, 0.02f);
    CHECK(args_parse_value(&app->args, &app->ui, "--night", "readable"));
    CHECK_NEAR(rgbf_luminance(app_frame(app).grade.light), 2, 1e-3f);
}

/* 35 N, noon at midwinter: 95 klux on a face turned to the sun, half of it on the ground */
TEST_F(Window, panel_shows_the_light_on_level_ground) {
    App *app = fixture->app;
    scene_start_at(&app->scene, 355, 12 * CLOCK_HOUR_S);
    app->ui.hud = HUD_FULL;
    app_draw_hud(app);
    CHECK(hud_shows(app, "12:00"));
    CHECK(hud_shows(app, "355"));
    char lux[32];
    const SkyLight *sky = sim_sky(&app->scene.sim);
    CHECK_REL(sky->sun_lux * sky->sun_dir.z, 47200.0f, 0.02f);
    snprintf(lux, sizeof lux, "%.0f", (double)(sky->sun_lux * sky->sun_dir.z));
    CHECK(hud_shows(app, lux));
    snprintf(lux, sizeof lux, "%.0f", (double)sky->sky_lux);
    CHECK(hud_shows(app, lux));
}

TEST_F(Window, scene_sets_the_day_and_hour_and_the_start_argument_wins) {
    App *app = fixture->app;
    app_free(app);
    app->args.scene = &WINTER_NOON;
    REQUIRE(app_init(app));
    CHECK_INT(sim_clock(&app->scene.sim)->day_of_year, 355);
    CHECK_NEAR(clock_hour(sim_clock(&app->scene.sim)), 12, 1e-6);
    app_free(app);
    REQUIRE(args_parse_value(&app->args, &app->ui, "--start", "80:3"));
    REQUIRE(app_init(app));
    CHECK_INT(sim_clock(&app->scene.sim)->day_of_year, 80);
    CHECK_NEAR(clock_hour(sim_clock(&app->scene.sim)), 3, 1e-6);
}

/* 21 June, noon, 35 N: 90 - 35 + 23.4 up; the moon is new and stands by the sun. 21 December: 31.6.
 * Places and keys keep their numbers across a gap. */
TEST_F(Window, panel_shows_the_heights_of_sun_and_moon_and_the_scenes_own_keys) {
    App *app = fixture->app;
    app->ui.hud = HUD_FULL;
    scene_start_at(&app->scene, 172, 12 * CLOCK_HOUR_S);
    app_draw_hud(app);
    CHECK(hud_shows(app, "78.4 deg"));
    CHECK(hud_shows(app, "77.5 deg")); /* as --almanac 172 prints it */
    CHECK(hud_shows(app, "0 %"));
    CHECK(hud_shows(app, "12:00:00 x60"));
    scene_start_at(&app->scene, 186, 12 * CLOCK_HOUR_S); /* full moon */
    app_draw_hud(app);
    CHECK(hud_shows(app, "100 %"));
    scene_start_at(&app->scene, 172, 0); /* 35 - 90 + 23.4 */
    app_draw_hud(app);
    CHECK(hud_shows(app, " -31.6 deg 0 lux"));
    app_free(app);
    app->args.scene = &WINTER_NOON;
    app->args.debug = true;
    REQUIRE(app_init(app));
    app_draw_hud(app);
    CHECK(hud_shows(app, "31.6 deg"));
    CHECK(hud_shows(app, "F5 start   F7 pond   2 snow"));
}

/* the marker's home, on ground that has a sea: not one of the level test grounds */
TEST_F(Window, game_without_arguments_starts_on_the_island) {
    App *app = fixture->app;
    REQUIRE(restart(app, (char *[]){ "game" }, 1));
    const Sim *sim = &app->scene.sim;
    CHECK_NEAR(sim->terrain.sea_level_m, 0, 0.0);
    CHECK_INT(sim->terrain.posts_x, 1024);
    CHECK(sim->terrain.max_height_m > 30);
    CHECK_NEAR(sim->world.ents[app->scene.marker].pos.x, ISLAND_HOME_X_M, 0.0);
    glr_shutdown();
}

static void start_at_winter_noon(Sim *sim) {
    sim_set_calendar(sim, 355, 12 * CLOCK_HOUR_S);
}

/* she jumps there; 0 when nothing is heard */
static float tone_of_a_landing_hz(App *app, Vec2 at) {
    Sim *sim = &app->scene.sim;
    sim_place_hero(sim, at);
    app_run_steps(app, 1);
    entity_jump(&sim->world.ents[sim->hero_entity]);
    for (int32_t i = 0; i < 2 * SIM_HZ; i++) {
        app_run_steps(app, 1);
        for (int32_t k = 0; k < app->heard.strike_count; k++) {
            if (app->heard.strikes[k].tone_pa > 0 && !app->heard.strikes[k].is_choir) {
                return app->heard.strikes[k].tone_hz;
            }
        }
    }
    return 0;
}
