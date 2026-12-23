/* main: settings + arguments, start-up wiring, the fixed 60 Hz loop with render
 * interpolation, the debug HUD, headless runs with PPM stills. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "glr.h"
#include "input_script.h"
#include "platform.h"
#include "scene.h"
#include "selftest.h"
#include "settings.h"

#define SETTINGS_PATH "settings.cfg"
#define MAX_STEPS_PER_FRAME 4
#define MAX_DUMPS 16
#define FPS_WINDOW_FRAMES 30
#define HUD_LINE_CHARS 200
#define PATH_CHARS 64
#define MS_PER_S 1000.0
#define SCRIPT_MAX_STEPS (30 * 60 * SIM_HZ) /* half an hour of play, about 14 MB */

static const Rgb HUD_COLOUR = { 160, 160, 170 };
static const Rgb HUD_DIM = { 110, 110, 120 };
static const char *HUD_KEYS = "wasd/arrows walk  shift run  space jump  v "
                              "view  z zoom  f1 hud  f11 fullscreen  esc quit";

typedef struct {
    bool headless, test, bench, debug;
    int32_t frames;
    int32_t ndump, dump_frame[MAX_DUMPS];
    const char *dump_path[MAX_DUMPS];
    const char *record_path, *play_path; /* input scripts; at most one of the two */
} Args;

typedef struct {
    Settings settings;
    Args args;
    Atlas world_atlas, fine_atlas;
    ViewOut out;
    Scene scene;
    InputState *input;
    Input in;
    InputScript script; /* the steps being recorded or played */
    double ms_step, ms_draw, ms_submit, fps;
} App;

static bool parse_args(App *app, int argc, char **argv);
static bool parse_dump(Args *a, const char *spec);
static bool app_init(App *app);
static void app_free(App *app);
static bool open_renderer(App *app, WindowMode mode);
static void app_step(App *app);
static void app_use_script(App *app);
static bool save_recording(const App *app);
static void app_draw(App *app, float alpha);
static void app_submit(App *app);
static void draw_hud(App *app);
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
        if (!save_recording(app)) {
            rc = 1;
        }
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
        bool takes_value = value && (!strcmp(key, "--view") || !strcmp(key, "--frames") ||
                                     !strcmp(key, "--seed") || !strcmp(key, "--dump") ||
                                     !strcmp(key, "--record") || !strcmp(key, "--play"));
        if (!strcmp(key, "--headless")) {
            a->headless = true;
        } else if (!strcmp(key, "--test")) {
            a->test = true;
        } else if (!strcmp(key, "--bench")) {
            a->bench = true;
        } else if (!strcmp(key, "--debug")) {
            a->debug = true;
        } else if (!strcmp(key, "--windowed")) {
            s->fullscreen = false;
        } else if (takes_value && !strcmp(key, "--view")) {
            char line[PATH_CHARS];
            snprintf(line, sizeof line, "view=%s", value);
            if (!settings_parse_line(s, line)) {
                return false;
            }
        } else if (takes_value && !strcmp(key, "--frames")) {
            a->frames = atoi(value);
        } else if (takes_value && !strcmp(key, "--seed")) {
            s->seed = (uint32_t)atoi(value);
        } else if (takes_value && !strcmp(key, "--dump")) {
            if (!parse_dump(a, value)) {
                return false;
            }
        } else if (takes_value && !strcmp(key, "--record")) {
            a->record_path = value;
        } else if (takes_value && !strcmp(key, "--play")) {
            a->play_path = value;
        } else {
            return false;
        }
        i += takes_value;
    }
    return s->cell_w % FINE_SCALE == 0 && s->cell_h % FINE_SCALE == 0 && s->fb_w > 0 &&
           s->fb_h > 0 && !(a->record_path && a->play_path);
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
    app->input = input_create(&s->input);
    if (!app->input) {
        goto fail;
    }
    bool scripted = app->args.record_path || app->args.play_path;
    if (scripted && !input_script_init(&app->script, SCRIPT_MAX_STEPS)) {
        goto fail;
    }
    if (app->args.play_path && !input_script_load(&app->script, app->args.play_path)) {
        goto fail;
    }
    /* writes the still empty script now: a path that cannot be written must not cost a session */
    if (app->args.record_path && !input_script_save(&app->script, app->args.record_path)) {
        goto fail;
    }
    scene_init(&app->scene, s->seed, s->view, s->cells_per_metre);
    return true;
fail:
    app_free(app);
    return false;
}

static void app_free(App *app) {
    input_script_shutdown(&app->script);
    input_destroy(app->input);
    view_out_free(&app->out);
    atlas_free(&app->world_atlas);
    atlas_free(&app->fine_atlas);
}

static bool open_renderer(App *app, WindowMode mode) {
    const Settings *s = &app->settings;
    PlatformConfig pc = { s->fb_w, s->fb_h, mode };
    GlrConfig gc = { s->fb_w,
                     s->fb_h,
                     app->out.world.cols,
                     app->out.world.rows,
                     app->out.fine.cols,
                     app->out.fine.rows,
                     mode == WINDOW_HIDDEN };
    if (!platform_open(pc)) {
        return false;
    }
    if (!glr_init(platform_gl_proc, gc, (AtlasPair){ &app->world_atlas, &app->fine_atlas })) {
        platform_close();
        return false;
    }
    return true;
}

static void app_step(App *app) {
    double t0 = platform_seconds();
    app_use_script(app);
    scene_apply_input(&app->scene, &app->in);
    scene_step(&app->scene);
    app->ms_step = (platform_seconds() - t0) * MS_PER_S;
}

/* a script being played replaces the step's input; one being recorded keeps a copy of it */
static void app_use_script(App *app) {
    if (app->args.play_path) {
        app->in = input_script_at(&app->script, app->scene.world.step);
    } else if (app->args.record_path) {
        input_script_append(&app->script, &app->in);
    }
}

static bool save_recording(const App *app) {
    const char *path = app->args.record_path;
    if (!path) {
        return true;
    }
    if (!input_script_save(&app->script, path)) {
        return false;
    }
    printf("recorded %u steps to %s\n", app->script.count, path);
    if (app->script.dropped) {
        printf("the script was full: the last %u steps are not in it\n", app->script.dropped);
    }
    return true;
}

static void app_draw(App *app, float alpha) {
    double t0 = platform_seconds();
    scene_draw(&app->scene, alpha, &app->out);
    if (app->args.debug) {
        draw_hud(app);
    }
    app->ms_draw = (platform_seconds() - t0) * MS_PER_S;
}

static void app_submit(App *app) {
    double t0 = platform_seconds();
    glr_draw(&app->out.world, &app->out.fine, app->out.scroll);
    app->ms_submit = (platform_seconds() - t0) * MS_PER_S;
}

static void draw_hud(App *app) {
    char line[HUD_LINE_CHARS];
    const Scene *s = &app->scene;
    const Entity *m = &s->world.ents[s->marker];
    snprintf(line, sizeof line, "fps %.0f  cpu step %.2f draw %.2f submit %.2f ms  gpu %.2f ms  %s",
             app->fps, app->ms_step, app->ms_draw, app->ms_submit, (double)glr_gpu_ms(),
             glr_renderer());
    grid_text(&app->out.world, (CellPos){ 1, 1 }, line, HUD_COLOUR);
    snprintf(line, sizeof line,
             "view %s  zoom %.0f cells/m  grid %dx%d  marker %.1f %.1f %.2f m  "
             "step %u",
             view_of(s->view)->name, (double)s->camera.cells_per_metre, app->out.world.cols - 1,
             app->out.world.rows - 1, (double)m->pos.x, (double)m->pos.y, (double)m->pos.z,
             s->world.step);
    grid_text(&app->out.world, (CellPos){ 1, 2 }, line, HUD_COLOUR);
    grid_text(&app->out.world, (CellPos){ 1, 3 }, HUD_KEYS, HUD_DIM);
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
        app_draw(app, 0.0f);
        sum_step += app->ms_step;
        sum_draw += app->ms_draw;
        for (int32_t d = 0; d < a->ndump; d++) {
            if (a->dump_frame[d] == f) {
                app_submit(app);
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
    const double step_s = SIM_DT_S;
    double prev = platform_seconds(), accumulator = 0, fps_t0 = prev;
    int32_t fps_n = 0;
    while (!input_frame_pressed(app->input, ACT_QUIT)) {
        platform_poll(app->input);
        handle_toggles(app);
        double now = platform_seconds();
        accumulator = fmin(accumulator + (now - prev), MAX_STEPS_PER_FRAME * step_s);
        prev = now;
        while (accumulator >= step_s) {
            input_take_step(app->input, SIM_DT_S, &app->in);
            app_step(app);
            accumulator -= step_s;
        }
        app_draw(app, (float)(accumulator / step_s));
        int32_t w, h;
        platform_drawable_size(&w, &h);
        glr_set_window(w, h);
        app_submit(app);
        platform_swap();
        if (++fps_n == FPS_WINDOW_FRAMES) {
            double t = platform_seconds();
            app->fps = FPS_WINDOW_FRAMES / (t - fps_t0);
            fps_t0 = t;
            fps_n = 0;
        }
    }
    glr_shutdown();
    platform_close();
    return 0;
}

static void handle_toggles(App *app) {
    if (input_frame_pressed(app->input, ACT_DEBUG_HUD)) {
        app->args.debug = !app->args.debug;
    }
    if (input_frame_pressed(app->input, ACT_FULLSCREEN)) {
        platform_toggle_fullscreen();
    }
}

static void usage(void) {
    fprintf(stderr,
            "usage: game [--windowed] [--debug] [--view topdown|side] [--seed N]\n"
            "            [--headless --frames N --dump <frame>:<still.ppm> ...] "
            "[--test] [--bench]\n"
            "            [--record <input.script> | --play <input.script>]\n"
            "settings: %s (key=value)\n",
            SETTINGS_PATH);
}
