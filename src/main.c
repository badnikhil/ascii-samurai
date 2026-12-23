/* main: settings + arguments, start-up wiring, the fixed 60 Hz loop with render
 * interpolation, the debug HUD, headless runs with PPM stills. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "glr.h"
#include "ground.h"
#include "ground_debug.h"
#include "hud.h"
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
#define GROUND_LINE_ROW 20 /* HUD rows: under the full panel */
#define GROUND_LINE_CHARS 64
static const Rgb GROUND_LINE_COLOUR = { 225, 228, 236 };

typedef struct {
    bool headless, test, bench;
    HudMode hud;
    int32_t frames;
    int32_t ndump, dump_frame[MAX_DUMPS];
    const char *dump_path[MAX_DUMPS];
} Args;

typedef struct {
    Settings settings;
    Args args;
    Atlas world_atlas, fine_atlas, hud_atlas;
    ViewOut out;
    Grid hud;
    Scene scene;
    GroundGrid ground;
    GroundDebug ground_debug;
    Input in;
    HudStats stats;
    double ms_step, ms_draw, ms_submit;
    double frame_start_s;
} App;

static bool parse_args(App *app, int argc, char **argv);
static bool parse_value_arg(App *app, const char *key, const char *value);
static bool parse_dump(Args *a, const char *spec);
static bool app_init(App *app);
static void app_free(App *app);
static GlrFrame app_frame(const App *app);
static bool open_renderer(App *app, WindowMode mode);
static void app_step(App *app);
static void step_ground(App *app);
static void app_draw(App *app, float alpha);
static void app_submit(App *app);
static void draw_hud(App *app);
static void draw_ground_line(App *app);
static bool parse_hud_mode(const char *name, HudMode *out_mode);
static void record_frame_stats(App *app);
static int run_headless(App *app);
static int run_window(App *app);
static void handle_toggles(App *app);
static void usage(void);

int main(int argc, char **argv) {
    App *app = calloc(1, sizeof *app);
    if (!app) {
        fprintf(stderr, "main: cannot allocate the app\n");
        return 1;
    }
    settings_defaults(&app->settings);
    if (!settings_load(&app->settings, SETTINGS_PATH) || !parse_args(app, argc, argv)) {
        usage();
        free(app);
        return 2;
    }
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
    return s->cell_w % FINE_SCALE == 0 && s->cell_h % FINE_SCALE == 0 && s->fb_w > 0 && s->fb_h > 0;
}

/* the arguments that take a value; false when the key is unknown or the value is bad */
static bool parse_value_arg(App *app, const char *key, const char *value) {
    Args *a = &app->args;
    Settings *s = &app->settings;
    if (!strcmp(key, "--view")) {
        char line[PATH_CHARS];
        snprintf(line, sizeof line, "view=%s", value);
        return settings_parse_line(s, line);
    }
    if (!strcmp(key, "--hud")) {
        return parse_hud_mode(value, &a->hud);
    }
    if (!strcmp(key, "--frames")) {
        a->frames = atoi(value);
        return true;
    }
    if (!strcmp(key, "--seed")) {
        s->seed = (uint32_t)atoi(value);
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
    atlas_path(HUD_CELL_W, HUD_CELL_H, path, sizeof path);
    if (!atlas_load(&app->hud_atlas, path) ||
        !grid_init(&app->hud, s->fb_w / HUD_CELL_W, s->fb_h / HUD_CELL_H)) {
        goto fail;
    }
    hud_stats_init(&app->stats);
    scene_init(&app->scene, s->seed, s->view, s->cells_per_metre);
    const GroundRect terrain_cells = { 0, 0, (int32_t)(TERRAIN_W * GROUND_CELLS_PER_M),
                                       (int32_t)(TERRAIN_H * GROUND_CELLS_PER_M) };
    if (!ground_init(&app->ground, terrain_cells) ||
        !ground_debug_init(&app->ground_debug, &app->ground)) {
        goto fail;
    }
    return true;
fail:
    app_free(app);
    return false;
}

static void app_free(App *app) {
    ground_debug_shutdown(&app->ground_debug);
    ground_shutdown(&app->ground);
    view_out_free(&app->out);
    grid_free(&app->hud);
    atlas_free(&app->hud_atlas);
    atlas_free(&app->world_atlas);
    atlas_free(&app->fine_atlas);
}

/* the layers glr composites, bottom first: the scrolled world and figure grids, then the HUD
 * overlay */
static GlrFrame app_frame(const App *app) {
    GlrFrame f = { 0 };
    glr_frame_push(&f, &app->out.world, &app->world_atlas, app->out.scroll, false);
    glr_frame_push(&f, &app->out.fine, &app->fine_atlas, app->out.scroll, false);
    glr_frame_push(&f, &app->hud, &app->hud_atlas, (Vec2){ 0, 0 }, true);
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
    step_ground(app);
    app->ms_step = (platform_seconds() - t0) * MS_PER_S;
}

/* the ground grid follows the marker; the calendar runs at real speed until the sim has a clock */
static void step_ground(App *app) {
    const Entity *marker = &app->scene.world.ents[app->scene.marker];
    const Vec2 focus = { marker->pos.x, marker->pos.y };
    ground_step(&app->ground, focus, SIM_DT_S);
    ground_debug_stain(&app->ground_debug, focus);
    ground_debug_step(&app->ground_debug, SIM_DT_S);
}

static void app_draw(App *app, float alpha) {
    double t0 = platform_seconds();
    app->scene.ground_debug = app->args.hud == HUD_FULL ? &app->ground_debug : NULL;
    scene_draw(&app->scene, alpha, &app->out);
    draw_hud(app);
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
                     app->settings.seed,
                     (float)s->world.step * SIM_DT_S,
                     s->world.nents };
    hud_draw(&app->hud, app->args.hud, &app->stats, &info);
    if (app->args.hud == HUD_FULL) {
        draw_ground_line(app);
    }
}

static void draw_ground_line(App *app) {
    char line[GROUND_LINE_CHARS];
    const GroundRect active = app->ground.active;
    snprintf(
        line, sizeof line, "ground active x %.0f..%.0f y %.0f..%.0f m",
        (double)((float)active.ix0 * GROUND_CELL_M), (double)((float)active.ix1 * GROUND_CELL_M),
        (double)((float)active.iy0 * GROUND_CELL_M), (double)((float)active.iy1 * GROUND_CELL_M));
    grid_text(&app->hud, (CellPos){ 1, GROUND_LINE_ROW }, line, GROUND_LINE_COLOUR);
    snprintf(line, sizeof line, "tiles woken %d  last slept %.1f s", app->ground_debug.wake_count,
             (double)app->ground_debug.last_slept_s);
    grid_text(&app->hud, (CellPos){ 1, GROUND_LINE_ROW + 1 }, line, GROUND_LINE_COLOUR);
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
        double now = platform_seconds();
        int32_t steps = timestep_advance(&clock, now - prev);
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
    glr_shutdown();
    platform_close();
    return 0;
}

static void handle_toggles(App *app) {
    if (app->in.pressed[ACT_DEBUG]) {
        app->args.hud = (HudMode)((app->args.hud + 1) % HUD_MODE_COUNT);
    }
    if (app->in.pressed[ACT_FULLSCREEN]) {
        platform_toggle_fullscreen();
    }
    if (app->in.pressed[ACT_SCREENSHOT]) {
        fprintf(stderr, "stills come from the offscreen path: ./game --headless "
                        "--dump <frame>:still.ppm\n");
    }
}

static void usage(void) {
    fprintf(stderr,
            "usage: game [--windowed] [--hud off|compact|full] [--view topdown|side] [--seed N]\n"
            "            [--headless --frames N --dump <frame>:<still.ppm> ...] "
            "[--test] [--bench]\n"
            "settings: %s (key=value)\n",
            SETTINGS_PATH);
}
