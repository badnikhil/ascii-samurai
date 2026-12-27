/* main.c itself: SDL key events in, the real window frame, on SDL's offscreen driver, so nothing
 * appears on a screen. What the keys do is in test_ui.c; here is that the app is wired to it. */
#define main game_main
#include "../src/main.c"
#undef main

#include <SDL.h>

#include "check.h"

#include "main_fixture.h"

#define FRAME_S (1.0001 * (double)SIM_DT_S)

static void press_hour_pause_and_place(App *app);
static void push_key(SDL_Scancode code);
static float dim_of_the_world(const App *app);
static bool window_is_fullscreen(void);
static float marker_x(const App *app);

int game_main(int argc, char **argv);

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

/* the sound so far is a whole file, and the renderer is gone */
TEST_F(Window, film_that_cannot_be_written_ends_the_run_and_closes_everything) {
    App *app = fixture->app;
    app->args.film_path = "/dev/full";
    app->args.wav_path = test_tmp_path("with_film.wav");
    app->args.frames = 3;
    CHECK_INT(run_headless(app), 1);
    CHECK(SDL_GL_GetCurrentContext() == NULL);
    FILE *file = fopen(app->args.wav_path, "rb");
    REQUIRE(file);
    uint32_t data_bytes = 0;
    fseek(file, 40, SEEK_SET);
    CHECK_INT(fread(&data_bytes, sizeof data_bytes, 1, file), 1);
    fseek(file, 0, SEEK_END);
    CHECK(data_bytes > 0);
    CHECK_INT(ftell(file), 44 + (int64_t)data_bytes);
    fclose(file);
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

static void press_hour_pause_and_place(App *app) {
    static const SDL_Scancode CODES[] = { SDL_SCANCODE_RIGHTBRACKET, SDL_SCANCODE_F6,
                                          SDL_SCANCODE_P };
    for (int32_t i = 0; i < 3; i++) {
        push_key(CODES[i]);
        window_frame(app, FRAME_S);
    }
    window_frame(app, FRAME_S);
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

static bool window_is_fullscreen(void) {
    return (SDL_GetWindowFlags(SDL_GL_GetCurrentWindow()) & SDL_WINDOW_FULLSCREEN) != 0;
}

static float marker_x(const App *app) {
    return app->scene.sim.world.ents[app->scene.marker].pos.x;
}
