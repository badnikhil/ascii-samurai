/* main.c itself: SDL key events in, the real window frame, on SDL's offscreen driver, so nothing
 * appears on a screen. What the keys do is in test_ui.c; here is that the app is wired to it. */
#define main game_main
#include "../src/main.c"
#undef main

#include <SDL.h>

#include "check.h"

#define SET_RUN_MPS 5.5f /* not the default, so that the settings show */
#define FRAME_S (1.0001 * (double)SIM_DT_S)

int game_main(int argc, char **argv);

typedef struct {
    App *app;
} Window;

static bool window_setup(Window *fixture);
static void window_teardown(Window *fixture);
static App *new_app(void);
static void push_key(SDL_Scancode code);
static float tone_of_a_landing_hz(App *app, Vec2 at);
static float dim_of_the_world(const App *app);
static bool hud_shows(const App *app, const char *text);
static bool window_is_fullscreen(void);

static bool restart(App *app, char **argv, int argc);
static void press_hour_pause_and_place(App *app);
static void start_at_winter_noon(Sim *sim);

/* a day and hour of its own, a gap in the places and in the keys */
static const SceneDef WINTER_NOON = {
    .name = "winter noon",
    .setup = start_at_winter_noon,
    .places = { { "start", { 48, 64 } }, { 0 }, { "pond", { 20, 20 } } },
    .key_names = { NULL, "snow" },
};

static float marker_x(const App *app);

FIXTURE(Window, window_setup, window_teardown)

TEST_F(Window, escape_stops_and_dims_the_world_and_shows_the_menu) {
    App *app = fixture->app;
    REQUIRE(app_open_renderer(app, WINDOW_SHOWN));
    window_frame(app, FRAME_S);
    CHECK_INT(sim_step_count(&app->scene.sim), 1);
    CHECK_NEAR(dim_of_the_world(app), 0.0f, 0.0);
    CHECK(!hud_shows(app, "PAUSED"));
    push_key(SDL_SCANCODE_ESCAPE);
    window_frame(app, FRAME_S);
    window_frame(app, FRAME_S);
    CHECK_INT(sim_step_count(&app->scene.sim), 1);
    CHECK(dim_of_the_world(app) > 0.0f);
    CHECK(hud_shows(app, "PAUSED"));
    glr_shutdown();
}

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

TEST_F(Window, f11_and_the_setting_switch_the_window) {
    App *app = fixture->app;
    REQUIRE(app_open_renderer(app, WINDOW_SHOWN));
    push_key(SDL_SCANCODE_F11);
    window_frame(app, FRAME_S);
    CHECK(window_is_fullscreen());
    app->ui.settings.fullscreen = false;
    window_frame(app, FRAME_S);
    CHECK(!window_is_fullscreen());
    glr_shutdown();
}

/* the keys wait in SDL's queue: one frame reads them all, and the closed window ends the loop */
TEST_F(Window, closing_the_window_ends_the_loop_and_saves) {
    App *app = fixture->app;
    app->ui.settings_path = test_tmp_path("settings.cfg");
    push_key(SDL_SCANCODE_ESCAPE);
    push_key(SDL_SCANCODE_DOWN);
    push_key(SDL_SCANCODE_RETURN);
    push_key(SDL_SCANCODE_LEFT);
    SDL_Event close = { .type = SDL_QUIT };
    SDL_PushEvent(&close);
    CHECK_INT(run_window(app), 0);
    Settings loaded;
    settings_defaults(&loaded);
    CHECK_INT(settings_load(&loaded, app->ui.settings_path, NULL), 0);
    CHECK_NEAR(loaded.cells_per_metre, 12.0f, 0.0);
}

/* the offscreen window has no focus unless it is given: then a step is heard, paused it is not */
TEST_F(Window, game_that_is_paused_goes_silent) {
    App *app = fixture->app;
    REQUIRE(app_open_renderer(app, WINDOW_SHOWN));
    app_run_steps(app, 1);
    CHECK_NEAR(app->heard.loudness, 0.49f, 1e-6f); /* 70 %, squared */
    push_key(SDL_SCANCODE_ESCAPE);
    window_frame(app, FRAME_S);
    CHECK_NEAR(app->heard.loudness, 0, 0.0);
    CHECK_INT(app->heard.strike_count, 0);
    glr_shutdown();
}

/* also the one step that this frame runs is posted in silence */
TEST_F(Window, game_behind_another_window_is_silent) {
    App *app = fixture->app;
    REQUIRE(app_open_renderer(app, WINDOW_SHOWN));
    SDL_HideWindow(SDL_GetKeyboardFocus());
    REQUIRE(!platform_has_focus());
    window_frame(app, FRAME_S);
    CHECK_INT(app->sound.posted, 2);
    CHECK_NEAR(app->sound.queue[0].loudness, 0, 0.0);
    CHECK_NEAR(app->heard.loudness, 0, 0.0);
    glr_shutdown();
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

/* prints one warning */
TEST_F(Window, game_without_a_sound_card_goes_on) {
    App *app = fixture->app;
    SDL_SetHintWithPriority(SDL_HINT_AUDIODRIVER, "there is none", SDL_HINT_OVERRIDE);
    SDL_Event close = { .type = SDL_QUIT };
    SDL_PushEvent(&close);
    CHECK_INT(run_window(app), 0);
}

TEST_F(Window, sound_card_takes_what_was_posted) {
    App *app = fixture->app;
    app_run_steps(app, 1);
    platform_open_sound(mix_for_card, &app->sound);
    for (int32_t i = 0; i < 100 && __atomic_load_n(&app->sound.taken, __ATOMIC_ACQUIRE) == 0; i++) {
        SDL_Delay(10);
    }
    platform_close();
    CHECK_INT(app->sound.taken, 1);
}

/* the file holds what the settings make of it, a step of the simulation after the other */
TEST_F(Window, wav_of_a_headless_run_has_its_length_and_is_not_silent) {
    App *app = fixture->app;
    app->args.wav_path = test_tmp_path("heard.wav");
    app->args.frames = 30;
    CHECK_INT(run_headless(app), 0);
    FILE *file = fopen(app->args.wav_path, "rb");
    REQUIRE(file);
    fseek(file, 0, SEEK_END);
    CHECK_INT(ftell(file), 44 + 24000 * 4);
    int16_t last[200] = { 0 }; /* its last 2 ms */
    fseek(file, -(long)sizeof last, SEEK_END);
    CHECK_INT(fread(last, sizeof *last, 200, file), 200);
    int32_t most = 0;
    for (int32_t i = 0; i < 200; i++) {
        most = abs(last[i]) > most ? abs(last[i]) : most;
    }
    CHECK(most > 10);
    fclose(file);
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

TEST_F(Window, film_shows_slow_time_and_look_off_blow_ends_it) {
    App *app = fixture->app;
    app->args.film_path = "/dev/null";
    app->args.frames = 12;
    app->scene.view = VIEW_WORLD;
    app->scene.blow.breath_steps = 1;
    const uint64_t before = (uint64_t)sim_step_count(&app->scene.sim);
    REQUIRE(run_headless(app) == 0);
    const uint64_t steps = (uint64_t)sim_step_count(&app->scene.sim) - before;
    CHECK(steps >= 5 && steps <= 9);
    char *argv[] = { "game", "--view", "world", "--look-off", "blow" };
    REQUIRE(restart(app, argv, 5));
    app->scene.blow.breath_steps = 1;
    CHECK_NEAR(ui_pace(&app->ui, &app->scene), 1, 0);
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

TEST_F(Window, without_debug_the_debug_keys_do_nothing) {
    REQUIRE(restart(fixture->app, (char *[]){ "game", "--scene", "core", "--hud", "full" }, 5));
    press_hour_pause_and_place(fixture->app);
    CHECK_INT(sim_step_count(&fixture->app->scene.sim), 4);
    CHECK_NEAR(clock_hour(sim_clock(&fixture->app->scene.sim)), 6, 0.01);
    CHECK_NEAR(marker_x(fixture->app), 48, 0.01);
    CHECK(!hud_shows(fixture->app, "F6"));
    glr_shutdown();
}

/* the hour, F6 and P arrive once each, and the frame after P stands still */
TEST_F(Window, with_debug_they_work_and_the_panel_names_them) {
    REQUIRE(restart(fixture->app, (char *[]){ "game", "--scene", "core", "--debug" }, 4));
    press_hour_pause_and_place(fixture->app);
    CHECK_INT(sim_step_count(&fixture->app->scene.sim), 2);
    CHECK_NEAR(clock_hour(sim_clock(&fixture->app->scene.sim)), 7, 0.01);
    CHECK_NEAR(marker_x(fixture->app), 64, 0.01);
    CHECK(hud_shows(fixture->app, "PAUSED"));
    CHECK(hud_shows(fixture->app, "F5 start   F6 hill top   F7 south-west edge"));
    CHECK(hud_shows(fixture->app, "P pause   . one step"));
    glr_shutdown();
}

TEST_F(Window, scene_argument_picks_the_scene) {
    REQUIRE(restart(fixture->app, (char *[]){ "game", "--scene", "flat", "--hud", "full" }, 5));
    window_frame(fixture->app, FRAME_S);
    CHECK_INT(fixture->app->scene.sim.world.nents, 1);
    CHECK(hud_shows(fixture->app, "flat"));
    CHECK(!args_parse_value(&fixture->app->args, &fixture->app->ui, "--scene",
                            "nosuch")); /* prints one line */
    glr_shutdown();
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

TEST(usage_lists_every_scene) {
    char text[4096];
    FILE *file = tmpfile();
    REQUIRE(file != NULL);
    args_usage(file);
    rewind(file);
    text[fread(text, 1, sizeof text - 1, file)] = '\0';
    fclose(file);
    for (int32_t i = 0; i < scene_count(); i++) {
        CHECK(strstr(text, scene_at(i)->summary) != NULL);
    }
}

TEST(start_argument_is_read_whole) {
    App *app = new_app();
    REQUIRE(app);
    static const char *const REFUSED[] = {
        "",        "172",    "172:",   "0:3", "366:3", "172:24",
        "172:nan", "172:-1", "172:3x", "x:3", ":3",    "172:inf"
    };
    for (size_t i = 0; i < sizeof REFUSED / sizeof REFUSED[0]; i++) {
        CHECK(!args_parse_value(&app->args, &app->ui, "--start", REFUSED[i]));
    }
    CHECK(args_parse_value(&app->args, &app->ui, "--start", "365:23.5"));
    CHECK_INT(app->args.start_day, 365);
    CHECK_NEAR(app->args.start_hour, 23.5, 0.0);
    free(app);
}

TEST(rain_argument_is_read_whole_and_the_game_starts_in_that_rain) {
    App *app = new_app();
    REQUIRE(app);
    static const char *const REFUSED[] = { "", "x", "8mm", "-1", "nan", "inf", "201" };
    for (size_t i = 0; i < sizeof REFUSED / sizeof REFUSED[0]; i++) {
        CHECK(!args_parse_value(&app->args, &app->ui, "--rain", REFUSED[i]));
        CHECK(!app->args.has_rain);
    }
    CHECK(args_parse_value(&app->args, &app->ui, "--rain", "0"));
    CHECK(app->args.has_rain);
    CHECK(args_parse_value(&app->args, &app->ui, "--rain", "8.5"));
    CHECK_NEAR(app->args.rain_mm_h, 8.5, 0);
    free(app);
}

TEST(seed_argument_is_checked_like_the_settings_line) {
    App *app = new_app();
    REQUIRE(app);
    CHECK(args_parse_value(&app->args, &app->ui, "--seed", "42"));
    CHECK_INT(app->ui.settings.seed, 42);
    CHECK(!args_parse_value(&app->args, &app->ui, "--seed", "3000000000"));
    CHECK(!args_parse_value(&app->args, &app->ui, "--seed", "x"));
    CHECK(!menu_has_unsaved(&app->ui.menu));
    free(app);
}

static bool window_setup(Window *fixture) {
    SDL_SetHintWithPriority(SDL_HINT_VIDEODRIVER, "offscreen", SDL_HINT_OVERRIDE);
    SDL_SetHintWithPriority(SDL_HINT_AUDIODRIVER, "dummy", SDL_HINT_OVERRIDE); /* no speaker */
    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        test_skip(TEST_SITE("SDL has no offscreen driver here"));
        return false;
    }
    fixture->app = new_app();
    if (!fixture->app) {
        return false;
    }
    fixture->app->ui.settings_path = test_tmp_path("unused.cfg");
    return app_init(fixture->app);
}

static void window_teardown(Window *fixture) {
    if (fixture->app) {
        app_free(fixture->app);
        free(fixture->app);
    }
    platform_close();
    SDL_ClearHints(); /* the picture tests need the real video driver */
}

/* with the default settings, but windowed and with a faster run; not yet started */
static App *new_app(void) {
    App *app = calloc(1, sizeof *app);
    if (app) {
        settings_defaults(&app->ui.settings);
        app->ui.settings.hero_pace.run_mps = SET_RUN_MPS;
        app->ui.settings.fullscreen = false;
    }
    return app;
}

/* the game started again as from the command line, with its window */
static bool restart(App *app, char **argv, int argc) {
    app_free(app);
    return args_parse(&app->args, &app->ui, argc, argv) && app_init(app) &&
           app_open_renderer(app, WINDOW_SHOWN);
}

static void press_hour_pause_and_place(App *app) {
    static const SDL_Scancode CODES[] = { SDL_SCANCODE_RIGHTBRACKET, SDL_SCANCODE_F6,
                                          SDL_SCANCODE_P };
    for (int32_t i = 0; i < 3; i++) {
        push_key(CODES[i]);
        window_frame(app, FRAME_S);
    }
    window_frame(app, FRAME_S);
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

static void push_key(SDL_Scancode code) {
    SDL_Event event = { .type = SDL_KEYDOWN };
    event.key.keysym.scancode = code;
    SDL_PushEvent(&event);
    event.type = SDL_KEYUP;
    SDL_PushEvent(&event);
}

static float dim_of_the_world(const App *app) {
    GlrFrame frame = app_frame(app);
    return frame.layers[frame.count - 1].dim_below;
}

/* a space in the text is a cell of the plate behind it */
static bool hud_shows(const App *app, const char *text) {
    int32_t cells = app->hud.cols * app->hud.rows, len = (int32_t)strlen(text);
    for (int32_t i = 0; i + len <= cells; i++) {
        int32_t same = 0;
        while (same < len && app->hud.cells[i + same].glyph ==
                                 (text[same] == ' ' ? GLYPH_PLATE : text[same] - GLYPH_FIRST)) {
            same++;
        }
        if (same == len) {
            return true;
        }
    }
    return false;
}

static bool window_is_fullscreen(void) {
    return (SDL_GetWindowFlags(SDL_GL_GetCurrentWindow()) & SDL_WINDOW_FULLSCREEN) != 0;
}

static float marker_x(const App *app) {
    return app->scene.sim.world.ents[app->scene.marker].pos.x;
}
