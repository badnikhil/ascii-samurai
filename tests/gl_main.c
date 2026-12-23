/* main.c itself: SDL key events in, the real window frame, on SDL's offscreen driver, so nothing
 * appears on a screen. What the keys do is in test_ui.c; here is that the app is wired to it. */
#define main game_main
#include "../src/main.c"
#undef main

#include <SDL.h>

#include "check.h"

#define FRAME_S (1.0001 * (double)SIM_DT_S)

int game_main(int argc, char **argv);

typedef struct {
    App *app;
} Window;

static bool window_setup(Window *fixture);
static void window_teardown(Window *fixture);
static App *new_app(void);
static void push_key(SDL_Scancode code);
static float dim_of_the_world(const App *app);
static bool hud_shows(const App *app, const char *text);
static bool window_is_fullscreen(void);

FIXTURE(Window, window_setup, window_teardown)

TEST_F(Window, escape_stops_and_dims_the_world_and_shows_the_menu) {
    App *app = fixture->app;
    REQUIRE(open_renderer(app, WINDOW_SHOWN));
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
    REQUIRE(open_renderer(app, WINDOW_SHOWN));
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

TEST(seed_argument_is_checked_like_the_settings_line) {
    App *app = new_app();
    REQUIRE(app);
    CHECK(parse_value_arg(app, "--seed", "42"));
    CHECK_INT(app->ui.settings.seed, 42);
    CHECK(!parse_value_arg(app, "--seed", "3000000000"));
    CHECK(!parse_value_arg(app, "--seed", "x"));
    CHECK(!menu_has_unsaved(&app->ui.menu));
    free(app);
}

static bool window_setup(Window *fixture) {
    SDL_SetHintWithPriority(SDL_HINT_VIDEODRIVER, "offscreen", SDL_HINT_OVERRIDE);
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

/* with the default settings, but windowed; not yet started */
static App *new_app(void) {
    App *app = calloc(1, sizeof *app);
    if (app) {
        settings_defaults(&app->ui.settings);
        app->ui.settings.fullscreen = false;
    }
    return app;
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

static bool hud_shows(const App *app, const char *text) {
    int32_t cells = app->hud.cols * app->hud.rows, len = (int32_t)strlen(text);
    for (int32_t i = 0; i + len <= cells; i++) {
        int32_t same = 0;
        while (same < len && app->hud.cells[i + same].glyph == text[same] - GLYPH_FIRST) {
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
