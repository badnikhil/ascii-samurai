/* main: settings + arguments, start-up wiring, the fixed 60 Hz loop with render
 * interpolation, the debug HUD, the pause menu, headless runs with PPM stills. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "glr.h"
#include "hud.h"
#include "menu.h"
#include "platform.h"
#include "scene.h"
#include "selftest.h"
#include "settings.h"
#include "timestep.h"

#define SETTINGS_PATH "settings.cfg"
#define MAX_DUMPS 16
#define PATH_CHARS 64
#define MS_PER_S 1000.0
#define HUD_CELL_W 12 /* the HUD reads better at the larger atlas size on 1920x1080 */
#define HUD_CELL_H 24
#define HUD_FULL_CELL_MIN_FB_W \
    960 /* a smaller picture halves the cells, or the panels do not fit */
#define HUD_FULL_CELL_MIN_FB_H 540
#define PAUSED_DIM 0.6f /* how much darker the world gets behind the pause menu */

typedef struct {
    bool headless, test, bench;
    HudMode hud;
    int32_t frames;
    int32_t ndump, dump_frame[MAX_DUMPS];
    const char *dump_path[MAX_DUMPS];
} Args;

typedef struct {
    Settings settings;   /* what this run uses, and what the menu shows */
    Settings saved;      /* what settings.cfg holds: no one-run flags, only what the menu changed */
    uint32_t world_seed; /* the running world's; settings.seed may be the next start's */
    Args args;
    Atlas world_atlas, fine_atlas, hud_atlas;
    ViewOut out;
    Grid hud;
    Scene scene;
    Menu menu;
    Input in;
    HudStats stats;
    double ms_step, ms_draw, ms_submit;
    double frame_start_s;
} App;

static bool parse_args(App *app, int argc, char **argv);
static bool parse_value_arg(App *app, const char *key, const char *value);
static bool parse_dump(Args *a, const char *spec);
static void use_baked_cell_size(Settings *s);
static bool app_init(App *app);
static void app_free(App *app);
static GlrFrame app_frame(const App *app);
static bool open_renderer(App *app, WindowMode mode);
static void app_step(App *app);
static void app_draw(App *app, float alpha);
static void app_submit(App *app);
static void draw_hud(App *app);
static bool parse_hud_mode(const char *name, HudMode *out_mode);
static void record_frame_stats(App *app);
static int run_headless(App *app);
static int run_window(App *app);
static void handle_toggles(App *app);
static void handle_menu(App *app);
static bool menu_key_down(const App *app, MenuKey key);
static void act_on_menu(App *app, MenuEvent event);
static void save_settings(App *app);
static void apply_live_settings(App *app, const Settings *before);
static bool parse_menu_screen(const char *name, MenuScreen *out_screen);
static void usage(void);

int main(int argc, char **argv) {
    App *app = calloc(1, sizeof *app);
    if (!app) {
        fprintf(stderr, "main: cannot allocate the app\n");
        return 1;
    }
    settings_defaults(&app->settings);
    settings_load(&app->settings, SETTINGS_PATH, stderr); /* a bad line warns; the game starts */
    app->saved = app->settings;
    if (!parse_args(app, argc, argv)) {
        usage();
        free(app);
        return 2;
    }
    use_baked_cell_size(&app->settings);
    int rc = 1;
    if (app->args.test) {
        rc = selftest_run(&app->settings);
    } else if (app->args.bench) {
        rc = bench_run(&app->settings);
    } else if (app_init(app)) {
        rc = app->args.headless ? run_headless(app) : run_window(app);
        app_free(app);
    }
    free(app);
    return rc;
}

static bool parse_args(App *app, int argc, char **argv) {
    Args *a = &app->args;
    Settings *s = &app->settings;
    a->frames = 600;
    for (int i = 1; i < argc; i++) {
        const char *key = argv[i], *value = i + 1 < argc ? argv[i + 1] : NULL;
        if (!strcmp(key, "--headless")) {
            a->headless = true;
        } else if (!strcmp(key, "--test")) {
            a->test = true;
        } else if (!strcmp(key, "--bench")) {
            a->bench = true;
        } else if (!strcmp(key, "--debug")) {
            a->hud = HUD_FULL;
        } else if (!strcmp(key, "--windowed")) {
            s->fullscreen = false;
        } else if (value && parse_value_arg(app, key, value)) {
            i++;
        } else {
            return false;
        }
    }
    return true;
}

/* the arguments that take a value; false when the key is unknown or the value is bad */
static bool parse_value_arg(App *app, const char *key, const char *value) {
    Args *a = &app->args;
    Settings *s = &app->settings;
    if (!strcmp(key, "--view") || !strcmp(key, "--seed")) { /* a settings row, for this run */
        char line[PATH_CHARS];
        snprintf(line, sizeof line, "%s=%s", key + strlen("--"), value);
        return settings_parse_line(s, line);
    }
    if (!strcmp(key, "--hud")) {
        return parse_hud_mode(value, &a->hud);
    }
    if (!strcmp(key, "--menu")) {
        return parse_menu_screen(value, &app->menu.screen);
    }
    if (!strcmp(key, "--frames")) {
        a->frames = atoi(value);
        return true;
    }
    if (!strcmp(key, "--dump")) {
        return parse_dump(a, value);
    }
    return false;
}

static bool parse_dump(Args *a, const char *spec) { /* "<frame>:<path.ppm>" */
    const char *colon = strchr(spec, ':');
    if (!colon || a->ndump >= MAX_DUMPS) {
        return false;
    }
    a->dump_frame[a->ndump] = atoi(spec);
    a->dump_path[a->ndump] = colon + 1;
    a->ndump++;
    return true;
}

/* Glyphs exist for a few cell sizes only; with any other one the game starts at the default. */
static void use_baked_cell_size(Settings *s) {
    if (atlas_is_baked(s->cell_w, s->cell_h) &&
        atlas_is_baked(s->cell_w / FINE_SCALE, s->cell_h / FINE_SCALE)) {
        return;
    }
    Settings defaults;
    settings_defaults(&defaults);
    fprintf(stderr, "settings: no glyphs for %dx%d cells; using the default %dx%d\n", s->cell_w,
            s->cell_h, defaults.cell_w, defaults.cell_h);
    s->cell_w = defaults.cell_w;
    s->cell_h = defaults.cell_h;
}

static bool app_init(App *app) {
    const Settings *s = &app->settings;
    char path[PATH_CHARS];
    atlas_path(s->cell_w, s->cell_h, path, sizeof path);
    if (!atlas_load(&app->world_atlas, path)) {
        goto fail;
    }
    atlas_path(s->cell_w / FINE_SCALE, s->cell_h / FINE_SCALE, path, sizeof path);
    if (!atlas_load(&app->fine_atlas, path)) {
        goto fail;
    }
    if (!view_out_init(&app->out, s->fb_w / s->cell_w, s->fb_h / s->cell_h)) {
        goto fail;
    }
    bool small = s->fb_w < HUD_FULL_CELL_MIN_FB_W || s->fb_h < HUD_FULL_CELL_MIN_FB_H;
    int32_t hud_w = small ? HUD_CELL_W / 2 : HUD_CELL_W;
    int32_t hud_h = small ? HUD_CELL_H / 2 : HUD_CELL_H;
    atlas_path(hud_w, hud_h, path, sizeof path);
    if (!atlas_load(&app->hud_atlas, path) ||
        !grid_init(&app->hud, s->fb_w / hud_w, s->fb_h / hud_h)) {
        goto fail;
    }
    hud_stats_init(&app->stats);
    scene_init(&app->scene, s->seed, s->view, s->cells_per_metre);
    app->world_seed = s->seed;
    return true;
fail:
    app_free(app);
    return false;
}

static void app_free(App *app) {
    view_out_free(&app->out);
    grid_free(&app->hud);
    atlas_free(&app->hud_atlas);
    atlas_free(&app->world_atlas);
    atlas_free(&app->fine_atlas);
}

/* the layers glr composites, bottom first: the scrolled world and figure grids, then the HUD
 * overlay, which carries the pause menu too and darkens the world while it is open */
static GlrFrame app_frame(const App *app) {
    GlrFrame f = { 0 };
    glr_frame_push(&f, &app->out.world, &app->world_atlas, app->out.scroll, false);
    glr_frame_push(&f, &app->out.fine, &app->fine_atlas, app->out.scroll, false);
    glr_frame_push(&f, &app->hud, &app->hud_atlas, (Vec2){ 0, 0 }, true);
    f.layers[f.count - 1].dim_below = menu_is_open(&app->menu) ? PAUSED_DIM : 0;
    return f;
}

static bool open_renderer(App *app, WindowMode mode) {
    const Settings *s = &app->settings;
    PlatformConfig pc = { s->fb_w, s->fb_h, mode };
    GlrConfig gc = { s->fb_w, s->fb_h, mode == WINDOW_HIDDEN };
    GlrFrame layout = app_frame(app);
    if (!platform_open(pc)) {
        return false;
    }
    if (!glr_init(platform_gl_proc, gc, &layout)) {
        platform_close();
        return false;
    }
    return true;
}

static void app_step(App *app) {
    double t0 = platform_seconds();
    scene_apply_input(&app->scene, &app->in);
    input_consume_sim(&app->in);
    scene_step(&app->scene);
    app->ms_step = (platform_seconds() - t0) * MS_PER_S;
}

static void app_draw(App *app, float alpha) {
    double t0 = platform_seconds();
    scene_draw(&app->scene, alpha, &app->out);
    draw_hud(app);
    menu_draw(&app->menu, &app->settings, &app->hud);
    app->ms_draw = (platform_seconds() - t0) * MS_PER_S;
}

static void app_submit(App *app) {
    double t0 = platform_seconds();
    GlrFrame frame = app_frame(app);
    glr_draw(&frame);
    app->ms_submit = (platform_seconds() - t0) * MS_PER_S;
}

static void draw_hud(App *app) {
    const Scene *s = &app->scene;
    HudInfo info = { glr_renderer_short(),
                     glr_gl_version(),
                     view_of(s->view)->name,
                     (float)MS_PER_S / (float)platform_display_hz(),
                     s->camera.cells_per_metre,
                     s->camera.look_at.x,
                     s->camera.look_at.y,
                     s->world.step,
                     app->world_seed,
                     (float)s->world.step * SIM_DT_S,
                     s->world.nents };
    hud_draw(&app->hud, app->args.hud, &app->stats, &info);
}

static bool parse_hud_mode(const char *name, HudMode *out_mode) {
    if (!strcmp(name, "off")) {
        *out_mode = HUD_OFF;
    } else if (!strcmp(name, "compact")) {
        *out_mode = HUD_COMPACT;
    } else if (!strcmp(name, "full")) {
        *out_mode = HUD_FULL;
    } else {
        return false;
    }
    return true;
}

/* one display frame's timings into the smoothed statistics; the frame time is wall time between
 * frames */
static void record_frame_stats(App *app) {
    double now = platform_seconds();
    float frame_ms = app->frame_start_s > 0 ? (float)((now - app->frame_start_s) * MS_PER_S) : 0;
    app->frame_start_s = now;
    HudSample sample = { frame_ms, (float)app->ms_step, (float)app->ms_draw, (float)app->ms_submit,
                         glr_gpu_ms() };
    hud_stats_record(&app->stats, sample);
}

static int run_headless(App *app) {
    const Args *a = &app->args;
    bool need_gl = a->ndump > 0;
    if (need_gl && !open_renderer(app, WINDOW_HIDDEN)) {
        return 1;
    }
    double t0 = platform_seconds(), sum_step = 0, sum_draw = 0;
    for (int32_t f = 0; f < a->frames; f++) {
        scene_script(&app->in, app->scene.world.step);
        app_step(app);
        app_draw(app, 1.0f);
        if (need_gl) {
            app_submit(app);
            glr_finish(); /* no swap here: finish so the GPU timer and the still are complete */
        }
        record_frame_stats(app);
        sum_step += app->ms_step;
        sum_draw += app->ms_draw;
        for (int32_t d = 0; d < a->ndump; d++) {
            if (a->dump_frame[d] == f) {
                if (!glr_read_ppm(a->dump_path[d])) {
                    fprintf(stderr, "main: cannot write %s\n", a->dump_path[d]);
                }
            }
        }
    }
    uint32_t hash = grid_hash(&app->out.world) ^ (grid_hash(&app->out.fine) * 31u);
    printf("%d steps in %.2f s: cpu step %.3f ms, draw %.3f ms; grid hash %08x\n", a->frames,
           platform_seconds() - t0, sum_step / a->frames, sum_draw / a->frames, hash);
    if (need_gl) {
        glr_shutdown();
        platform_close();
    }
    return 0;
}

static int run_window(App *app) {
    if (!open_renderer(app, app->settings.fullscreen ? WINDOW_FULLSCREEN : WINDOW_SHOWN)) {
        return 1;
    }
    Timestep clock = { 0 };
    double prev = platform_seconds();
    while (!app->in.pressed[ACT_QUIT]) {
        platform_poll(&app->in);
        handle_toggles(app);
        handle_menu(app);
        double now = platform_seconds();
        int32_t steps = timestep_advance(&clock, menu_sim_elapsed_s(&app->menu, now - prev));
        prev = now;
        for (int32_t i = 0; i < steps; i++) {
            app_step(app);
        }
        app_draw(app, timestep_alpha(&clock));
        int32_t w, h;
        platform_drawable_size(&w, &h);
        glr_set_window(w, h);
        app_submit(app);
        platform_swap();
        record_frame_stats(app);
    }
    if (app->menu.unsaved) { /* the window was closed on the settings screen */
        save_settings(app);
    }
    glr_shutdown();
    platform_close();
    return 0;
}

static void handle_toggles(App *app) {
    if (app->in.pressed[ACT_DEBUG]) {
        app->args.hud = (HudMode)((app->args.hud + 1) % HUD_MODE_COUNT);
    }
    if (app->in.pressed[ACT_FULLSCREEN]) { /* the setting follows, so the menu shows the truth */
        app->settings.fullscreen = !app->settings.fullscreen;
        platform_set_fullscreen(app->settings.fullscreen);
    }
    if (app->in.pressed[ACT_SCREENSHOT]) {
        fprintf(stderr, "stills come from the offscreen path: ./game --headless "
                        "--dump <frame>:still.ppm\n");
    }
    input_consume_app(&app->in);
}

/* the pause menu: this frame's keys in, then whatever its events ask of the app */
static void handle_menu(App *app) {
    bool paused = menu_is_open(&app->menu);
    app->settings.view =
        app->scene.view; /* V may have switched it: the menu shows the one in use */
    Settings before = app->settings;
    for (int32_t key = 0; key < MENU_KEY_COUNT; key++) {
        if (menu_key_down(app, (MenuKey)key)) {
            act_on_menu(app, menu_press(&app->menu, (MenuKey)key, &app->settings));
        }
    }
    apply_live_settings(app, &before);
    input_consume_menu(&app->in);
    if (paused) { /* also in the frame that resumes: Space on Resume is not a jump */
        input_consume_sim(&app->in);
    }
}

static bool menu_key_down(const App *app, MenuKey key) {
    static const Action ACTION_OF[MENU_KEY_COUNT] = {
        [MENU_KEY_UP] = ACT_MENU_UP,         [MENU_KEY_DOWN] = ACT_MENU_DOWN,
        [MENU_KEY_LEFT] = ACT_MENU_LEFT,     [MENU_KEY_RIGHT] = ACT_MENU_RIGHT,
        [MENU_KEY_SELECT] = ACT_MENU_SELECT, [MENU_KEY_BACK] = ACT_MENU,
    };
    bool space_selects = key == MENU_KEY_SELECT && app->in.pressed[ACT_PRIMARY];
    return app->in.pressed[ACTION_OF[key]] || space_selects;
}

static void act_on_menu(App *app, MenuEvent event) {
    switch (event) {
    case MENU_EVENT_NONE: break;
    case MENU_EVENT_CHANGED:
        settings_copy_row(&app->saved, &app->settings,
                          menu_settings_row(&app->menu, &app->settings));
        break;
    case MENU_EVENT_SAVE: save_settings(app); break;
    case MENU_EVENT_QUIT: app->in.pressed[ACT_QUIT] = true; break;
    }
}

static void save_settings(App *app) {
    app->menu.unsaved = false;
    if (!settings_save(&app->saved, SETTINGS_PATH, stderr)) {
        fprintf(stderr, "main: the changed settings hold for this run only\n");
    }
}

/* the settings that show at once; the others wait for the next start */
static void apply_live_settings(App *app, const Settings *before) {
    const Settings *s = &app->settings;
    if (s->fullscreen != before->fullscreen) {
        platform_set_fullscreen(s->fullscreen);
    }
    if (s->view != before->view || s->cells_per_metre != before->cells_per_metre) {
        scene_set_display(&app->scene, s->view, s->cells_per_metre);
    }
}

static bool parse_menu_screen(const char *name, MenuScreen *out_screen) {
    if (!strcmp(name, "main")) {
        *out_screen = MENU_MAIN;
    } else if (!strcmp(name, "settings")) {
        *out_screen = MENU_SETTINGS;
    } else {
        return false;
    }
    return true;
}

static void usage(void) {
    fprintf(stderr,
            "usage: game [--windowed] [--hud off|compact|full] [--view topdown|side] [--seed N]\n"
            "            [--headless --frames N --dump <frame>:<still.ppm> ...] "
            "[--test] [--bench]\n"
            "            [--menu main|settings]   a headless still with the pause menu drawn\n"
            "settings: %s (key=value)\n",
            SETTINGS_PATH);
}
