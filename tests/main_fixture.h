/* main_fixture: what the tests of main share: gl_main.c, gl_app.c. */
#ifndef MAIN_FIXTURE_H
#define MAIN_FIXTURE_H
#include <stdlib.h>
#include <string.h>

#include <SDL.h>

#include "check.h"

#include "app.h"

#define SET_RUN_MPS 5.5f /* not the default, so that the settings show */

typedef struct {
    App *app;
} Window;

static inline bool window_setup(Window *fixture);
static inline void window_teardown(Window *fixture);
static inline App *new_app(void);
static inline bool restart(App *app, char **argv, int argc);
static inline bool hud_shows(const App *app, const char *text);

static inline bool window_setup(Window *fixture) {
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

static inline void window_teardown(Window *fixture) {
    if (fixture->app) {
        app_free(fixture->app);
        free(fixture->app);
    }
    platform_close();
    SDL_ClearHints(); /* the picture tests need the real video driver */
}

/* with the default settings, but windowed and with a faster run; not yet started */
static inline App *new_app(void) {
    App *app = calloc(1, sizeof *app);
    if (app) {
        settings_defaults(&app->ui.settings);
        app->ui.settings.hero_pace.run_mps = SET_RUN_MPS;
        app->ui.settings.fullscreen = false;
    }
    return app;
}

/* the game started again as from the command line, with its window */
static inline bool restart(App *app, char **argv, int argc) {
    app_free(app);
    return args_parse(&app->args, &app->ui, argc, argv) && app_init(app) &&
           app_open_renderer(app, WINDOW_SHOWN);
}

/* a space in the text is a cell of the plate behind it */
static inline bool hud_shows(const App *app, const char *text) {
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
#endif
