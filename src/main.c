/* main: settings + arguments, start-up wiring, the fixed 60 Hz loop with render
 * interpolation, the debug HUD, headless runs with PPM stills. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "almanac.h"
#include "celestial.h"
#include "debug_pace.h"
#include "glr.h"
#include "hud.h"
#include "input_script.h"
#include "moon.h"
#include "platform.h"
#include "scene.h"
#include "settings.h"
#include "sun.h"
#include "timestep.h"
#include "view_layers.h"

#define SETTINGS_PATH "settings.cfg"
#define MAX_DUMPS 16
#define PATH_CHARS 64
#define MS_PER_S 1000.0
#define SCRIPT_MAX_STEPS (30 * 60 * SIM_HZ) /* half an hour of play, about 14 MB */
#define HUD_CELL_W 12 /* the HUD reads better at the larger atlas size on 1920x1080 */
#define HUD_CELL_H 24
#define KEY_LINE_CHARS 160 /* one row of the HUD at 1920x1080 */
#define PLACE_1_F_KEY 5    /* ACT_DEBUG_PLACE_1 is on F5 */

static const char *const DEBUG_KEYS_TEXT =
    "P pause   . one step   , slow motion   [ ] hour   - = day   T time x1 / x60 / x600";

typedef struct {
    bool headless;
    bool debug;            /* the debug keys work */
    const SceneDef *scene; /* NULL: the default */
    HudMode hud;
    int32_t frames;
    int32_t almanac_day; /* --almanac: print that day's sun and moon and exit; 0 = not asked */
    int32_t ndump, dump_frame[MAX_DUMPS];
    const char *dump_path[MAX_DUMPS];
    const char *record_path, *play_path; /* input scripts; at most one of the two */
} Args;

typedef struct {
    Settings settings;
    Args args;
    Atlas world_atlas, fine_atlas, hud_atlas;
    ViewOut out;
    Grid hud;
    Scene scene;
    InputState *input;
    InputScript script; /* the steps being recorded or played */
    DebugPace pace;
    char scene_keys[KEY_LINE_CHARS]; /* the scene's part of the key legend */
    HudStats stats;
    double ms_step, ms_draw, ms_submit;
    double frame_start_s;
} App;

static bool parse_args(App *app, int argc, char **argv);
static bool parse_value_arg(App *app, const char *key, const char *value);
static bool parse_dump(Args *a, const char *spec);
static bool parse_scene(const char *name, const SceneDef **out_scene);
static bool app_init(App *app);
static void app_free(App *app);
static GlrFrame app_frame(const App *app);
static bool open_renderer(App *app, WindowMode mode);
static void app_run_steps(App *app, int32_t steps);
static void app_step_built_in_script(App *app);
static bool save_recording(const App *app);
static void app_draw(App *app, float alpha);
static void app_submit(App *app);
static void draw_hud(App *app);
static void look_at_sky(HudInfo *info);
static void write_scene_keys(const SceneDef *def, char out[KEY_LINE_CHARS]);
static bool parse_hud_mode(const char *name, HudMode *out_mode);
static void record_frame_stats(App *app);
static int run_headless(App *app);
static void print_sim_summary(const Sim *sim);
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
    if (app->args.almanac_day) {
        almanac_print(stdout, app->args.almanac_day, SITE_LATITUDE_RAD);
        rc = 0;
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
        if (!strcmp(key, "--headless")) {
            a->headless = true;
        } else if (!strcmp(key, "--debug")) {
            a->hud = HUD_FULL;
            a->debug = true;
        } else if (!strcmp(key, "--windowed")) {
            s->fullscreen = false;
        } else if (value && parse_value_arg(app, key, value)) {
            i++;
        } else {
            return false;
        }
    }
    return s->cell_w % FINE_SCALE == 0 && s->cell_h % FINE_SCALE == 0 && s->fb_w > 0 &&
           s->fb_h > 0 && !(a->record_path && a->play_path);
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
    if (!strcmp(key, "--scene")) {
        return parse_scene(value, &a->scene);
    }
    if (!strcmp(key, "--frames")) {
        a->frames = atoi(value);
        return true;
    }
    if (!strcmp(key, "--almanac")) {
        char *end;
        long day = strtol(value, &end, 10);
        a->almanac_day = (int32_t)day;
        return *end == '\0' && day >= 1 && day <= ALMANAC_LAST_DAY;
    }
    if (!strcmp(key, "--seed")) {
        s->seed = (uint32_t)atoi(value);
        return true;
    }
    if (!strcmp(key, "--dump")) {
        return parse_dump(a, value);
    }
    if (!strcmp(key, "--record")) {
        a->record_path = value;
        return true;
    }
    if (!strcmp(key, "--play")) {
        a->play_path = value;
        return true;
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

static bool parse_scene(const char *name, const SceneDef **out_scene) {
    *out_scene = scene_find(name);
    if (!*out_scene) {
        fprintf(stderr, "main: there is no scene \"%s\"\n", name);
    }
    return *out_scene != NULL;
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
    InputConfig keys = s->input;
    if (!app->args.debug) {
        input_config_drop_debug_keys(&keys);
    }
    app->input = input_create(&keys);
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
    /* a path that cannot be written must stop the game now, not cost a session at its end */
    if (app->args.record_path && !input_script_touch(app->args.record_path)) {
        goto fail;
    }
    if (app->args.play_path) {
        input_play_from(app->input, &app->script);
    } else if (app->args.record_path && !app->args.headless) {
        input_record_to(app->input, &app->script);
    }
    atlas_path(HUD_CELL_W, HUD_CELL_H, path, sizeof path);
    if (!atlas_load(&app->hud_atlas, path) ||
        !grid_init(&app->hud, s->fb_w / HUD_CELL_W, s->fb_h / HUD_CELL_H)) {
        goto fail;
    }
    hud_stats_init(&app->stats);
    SceneConfig scene_config = { .def = app->args.scene,
                                 .sim = { .seed = s->seed },
                                 .view = s->view,
                                 .cells_per_metre = s->cells_per_metre };
    if (!scene_init(&app->scene, &scene_config)) {
        goto fail;
    }
    write_scene_keys(app->scene.def, app->scene_keys);
    return true;
fail:
    app_free(app);
    return false;
}

static void app_free(App *app) {
    scene_shutdown(&app->scene);
    input_script_shutdown(&app->script);
    input_destroy(app->input);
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
    view_out_push_layers(&app->out, (ViewAtlases){ &app->world_atlas, &app->fine_atlas }, &f);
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

/* the steps of a window frame, or of a headless frame that plays a script */
static void app_run_steps(App *app, int32_t steps) {
    if (steps == 0) {
        return;
    }
    double t0 = platform_seconds();
    scene_run_steps(&app->scene, app->input, steps);
    app->ms_step = (platform_seconds() - t0) * MS_PER_S / steps;
}

/* a headless step without --play */
static void app_step_built_in_script(App *app) {
    double t0 = platform_seconds();
    Input in;
    scene_script(&app->scene, &in);
    if (app->args.record_path) {
        input_script_append(&app->script, &in);
    }
    scene_step(&app->scene, &in);
    app->ms_step = (platform_seconds() - t0) * MS_PER_S;
}

static bool save_recording(const App *app) {
    const char *path = app->args.record_path;
    if (!path || app->script.count == 0) { /* no steps: an older recording there is kept */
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
    HudInfo info = {
        .renderer = glr_renderer_short(),
        .gl_version = glr_gl_version(),
        .view_name = view_of(s->view)->name,
        .display_period_ms = (float)MS_PER_S / (float)platform_display_hz(),
        .cols_per_m = s->camera.cells_per_metre,
        .cam_x_m = s->camera.look_at.x,
        .cam_y_m = s->camera.look_at.y,
        .step = sim_step_count(&s->sim),
        .seed = sim_seed(&s->sim),
        .sim_time_s = (float)sim_time_s(&s->sim),
        .entities = s->sim.world.nents,
        .scene_name = s->def->name,
        .pace = debug_pace_name(&app->pace),
        .clock = *sim_clock(&s->sim),
    };
    if (app->args.hud == HUD_FULL) { /* its sines only where they are shown */
        look_at_sky(&info);
    }
    if (app->args.debug) {
        info.key_lines[0] = DEBUG_KEYS_TEXT;
        info.key_lines[1] = app->scene_keys;
    }
    hud_draw(&app->hud, app->args.hud, &app->stats, &info);
}

/* where the sun and the moon stand at info->clock */
static void look_at_sky(HudInfo *info) {
    const SimClock *clock = &info->clock;
    double day = clock_calendar_day(clock);
    float sun_rad = sun_altitude_rad(clock->day_of_year, clock->day_s, SITE_LATITUDE_RAD);
    float moon_rad = celestial_altitude_rad(moon_direction(day, SITE_LATITUDE_RAD));
    info->sun_altitude_deg = sun_rad / (float)CELESTIAL_RAD_PER_DEG;
    info->moon_altitude_deg = moon_rad / (float)CELESTIAL_RAD_PER_DEG;
    info->moon_lit = moon_illuminated_fraction(moon_phase_angle_rad(day));
}

/* "F5 start   F6 hill top ...   1 throw a stone"; what does not fit is cut off */
static void write_scene_keys(const SceneDef *def, char out[KEY_LINE_CHARS]) {
    size_t used = 0;
    out[0] = '\0';
    for (int32_t i = 0; i < SCENE_PLACES && used < KEY_LINE_CHARS; i++) {
        used += (size_t)snprintf(out + used, KEY_LINE_CHARS - used, "%sF%d %s", i ? "   " : "",
                                 PLACE_1_F_KEY + i, def->places[i].name);
    }
    for (int32_t i = 0; i < SCENE_KEYS && used < KEY_LINE_CHARS; i++) {
        if (def->key_names[i]) {
            used += (size_t)snprintf(out + used, KEY_LINE_CHARS - used, "   %d %s", 1 + i,
                                     def->key_names[i]);
        }
    }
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
        if (a->play_path) {
            app_run_steps(app, 1);
        } else {
            app_step_built_in_script(app);
        }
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
    print_sim_summary(&app->scene.sim);
    if (need_gl) {
        glr_shutdown();
        platform_close();
    }
    return 0;
}

/* the same seed and frame count print the same line in either view: the sim knows no view */
static void print_sim_summary(const Sim *sim) {
    const SimClock *clock = sim_clock(sim);
    ClockTime time = clock_time_of_day(clock);
    printf("sim: seed %u, step %u, %.2f s simulated, clock %02d:%02d:%02d day %d year %d, "
           "sim hash %08x\n",
           sim_seed(sim), sim_step_count(sim), sim_time_s(sim), time.hour, time.minute, time.second,
           clock->day_of_year, clock->year, sim_hash(sim));
}

static int run_window(App *app) {
    if (!open_renderer(app, app->settings.fullscreen ? WINDOW_FULLSCREEN : WINDOW_SHOWN)) {
        return 1;
    }
    Timestep clock = { 0 };
    double prev = platform_seconds();
    while (!input_frame_pressed(app->input, ACT_QUIT)) {
        platform_poll(app->input);
        handle_toggles(app);
        double now = platform_seconds();
        int32_t steps = debug_pace_steps(&app->pace, app->input, &clock, now - prev);
        prev = now;
        app_run_steps(app, steps);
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
    if (input_frame_pressed(app->input, ACT_DEBUG_HUD)) {
        app->args.hud = (HudMode)((app->args.hud + 1) % HUD_MODE_COUNT);
    }
    if (input_frame_pressed(app->input, ACT_FULLSCREEN)) {
        platform_toggle_fullscreen();
    }
}

static void usage(void) {
    fprintf(stderr,
            "usage: game [--scene NAME] [--debug] [--windowed] [--hud off|compact|full]\n"
            "            [--view topdown|side] [--seed N]\n"
            "            [--headless --frames N --dump <frame>:<still.ppm> ...]\n"
            "            [--almanac DAY]   the sun and the moon through day 1..365 as a table\n"
            "            [--record <input.script> | --play <input.script>]\n"
            "settings: %s (key=value)\n"
            "scenes:\n",
            SETTINGS_PATH);
    for (int32_t i = 0; i < scene_count(); i++) {
        fprintf(stderr, "    %-10s %s\n", scene_at(i)->name, scene_at(i)->summary);
    }
}
