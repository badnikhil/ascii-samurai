/* main: settings + arguments, start-up wiring, the fixed 60 Hz loop with render
 * interpolation, the debug HUD, the pause menu, headless runs with PPM stills. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "almanac.h"
#include "celestial.h"
#include "glr.h"
#include "hud.h"
#include "input_script.h"
#include "platform.h"
#include "scene.h"
#include "settings.h"
#include "ui.h"
#include "view_layers.h"

#define SETTINGS_PATH "settings.cfg"
#define MAX_DUMPS 16
#define PATH_CHARS 64
#define MS_PER_S 1000.0
#define WIND_LINE_CHARS 160                 /* one row of the HUD at 1920x1080 */
#define SCRIPT_MAX_STEPS (30 * 60 * SIM_HZ) /* half an hour of play, about 14 MB */
#define HUD_CELL_W 12 /* the HUD reads better at the larger atlas size on 1920x1080 */
#define HUD_CELL_H 24
/* a smaller picture halves the HUD cells, or the panels do not fit */
#define HUD_FULL_CELL_MIN_FB_W 960
#define HUD_FULL_CELL_MIN_FB_H 540
#define GROUND_LINE_CHARS 64
static const Rgb GROUND_LINE_COLOUR = { 225, 228, 236 };

typedef struct {
    bool headless;
    int32_t frames;
    int32_t almanac_day; /* --almanac: print that day's sun and moon and exit; 0 = not asked */
    int32_t start_day;   /* --start: the calendar day and hour the world begins at; 0 = not asked */
    double start_hour;
    int32_t ndump, dump_frame[MAX_DUMPS];
    const char *dump_path[MAX_DUMPS];
    const char *record_path, *play_path; /* input scripts; at most one of the two */
} Args;

typedef struct {
    Ui ui; /* with the settings */
    Args args;
    Atlas world_atlas, fine_atlas, hud_atlas;
    ViewOut out;
    Grid hud;
    Scene scene;
    InputState *input;
    InputScript script; /* the steps being recorded or played */
    HudStats stats;
    double ms_step, ms_draw, ms_submit;
    double frame_start_s;
} App;

static bool parse_args(App *app, int argc, char **argv);
static bool parse_value_arg(App *app, const char *key, const char *value);
static bool parse_dump(Args *a, const char *spec);
static bool parse_start(Args *a, const char *spec);
static void use_baked_cell_size(Settings *s);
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
static void draw_wind_line(Grid *hud, const Scene *s);
static bool parse_hud_mode(const char *name, HudMode *out_mode);
static void draw_ground_lines(App *app);
static void record_frame_stats(App *app);
static int run_headless(App *app);
static void print_sim_summary(const Sim *sim);
static int run_window(App *app);
static void window_frame(App *app, double elapsed_s);
static bool parse_menu_screen(const char *name, MenuScreen *out_screen);
static void usage(void);

int main(int argc, char **argv) {
    App *app = calloc(1, sizeof *app);
    if (!app) {
        fprintf(stderr, "main: cannot allocate the app\n");
        return 1;
    }
    settings_defaults(&app->ui.settings);
    settings_load(&app->ui.settings, SETTINGS_PATH, stderr); /* a bad line warns; the game starts */
    app->ui.settings_path = SETTINGS_PATH;
    if (!parse_args(app, argc, argv)) {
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
    Settings *s = &app->ui.settings;
    a->frames = 600;
    for (int i = 1; i < argc; i++) {
        const char *key = argv[i], *value = i + 1 < argc ? argv[i + 1] : NULL;
        if (!strcmp(key, "--headless")) {
            a->headless = true;
        } else if (!strcmp(key, "--debug")) {
            app->ui.hud = HUD_FULL;
        } else if (!strcmp(key, "--windowed")) {
            s->fullscreen = false;
        } else if (value && parse_value_arg(app, key, value)) {
            i++;
        } else {
            return false;
        }
    }
    return !(a->record_path && a->play_path);
}

/* the arguments that take a value; false when the key is unknown or the value is bad */
static bool parse_value_arg(App *app, const char *key, const char *value) {
    Args *a = &app->args;
    Settings *s = &app->ui.settings;
    if (!strcmp(key, "--view") || !strcmp(key, "--seed") || !strcmp(key, "--night")) {
        /* a settings row, for this run */
        char line[PATH_CHARS];
        snprintf(line, sizeof line, "%s=%s", key + strlen("--"), value);
        return settings_parse_line(s, line);
    }
    if (!strcmp(key, "--hud")) {
        return parse_hud_mode(value, &app->ui.hud);
    }
    if (!strcmp(key, "--menu")) {
        return parse_menu_screen(value, &app->ui.menu.screen);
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
    if (!strcmp(key, "--start")) {
        return parse_start(a, value);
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

/* "<day of the year>:<hour>", 1..365 and 0..24, the hour with decimals */
static bool parse_start(Args *a, const char *spec) {
    char *end;
    long day = strtol(spec, &end, 10);
    if (end == spec || *end != ':' || day < 1 || day > CLOCK_DAYS_PER_YEAR) {
        return false;
    }
    const char *hour_text = end + 1;
    a->start_hour = strtod(hour_text, &end);
    a->start_day = (int32_t)day;
    return end != hour_text && *end == '\0' && a->start_hour >= 0 && a->start_hour < 24;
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
    use_baked_cell_size(&app->ui.settings);
    const Settings *s = &app->ui.settings;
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
    /* a path that cannot be written must stop the game now, not cost a session at its end */
    if (app->args.record_path && !input_script_touch(app->args.record_path)) {
        goto fail;
    }
    if (app->args.play_path) {
        input_play_from(app->input, &app->script);
    } else if (app->args.record_path && !app->args.headless) {
        input_record_to(app->input, &app->script);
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
    Vec2 east_at_speed = { s->wind_speed_mps, 0 };
    Vec2 held_wind_mps = vec2_rot(east_at_speed, s->wind_heading_deg * (PI_F / 180));
    SimConfig sim_config = {
        .seed = s->seed, .wind = { .hold_mean = s->wind_hold, .held_mean_mps = held_wind_mps }
    };
    if (!scene_init(&app->scene, &sim_config, s->view, s->cells_per_metre)) {
        goto fail;
    }
    app->scene.debug_layers = s->wind_arrows ? DEBUG_LAYER_WIND : 0;
    if (app->args.start_day) {
        scene_start_at(&app->scene, app->args.start_day, app->args.start_hour * CLOCK_HOUR_S);
    }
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
 * overlay, which carries the pause menu too and darkens the world while it is open */
static GlrFrame app_frame(const App *app) {
    GlrFrame f = { 0 };
    view_out_push_layers(&app->out, (ViewAtlases){ &app->world_atlas, &app->fine_atlas }, &f);
    glr_frame_push(&f, &app->hud, &app->hud_atlas, (Vec2){ 0, 0 }, true);
    f.layers[f.count - 1].dim_below = ui_world_dim(&app->ui);
    f.lit = true;
    f.grade = scene_grade(&app->scene, app->ui.settings.night);
    return f;
}

static bool open_renderer(App *app, WindowMode mode) {
    const Settings *s = &app->ui.settings;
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

/* a headless step without --play: the scene's own script stands in for the keys */
static void app_step_built_in_script(App *app) {
    double t0 = platform_seconds();
    Input in;
    scene_script(&in, sim_step_count(&app->scene.sim));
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
    app->scene.show_ground_debug = app->ui.hud == HUD_FULL;
    scene_draw(&app->scene, alpha, &app->out);
    draw_hud(app);
    if (app->scene.show_ground_debug) {
        draw_ground_lines(app);
    }
    menu_draw(&app->ui.menu, &app->ui.settings, &app->hud);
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
    const SkyLight *sky = sim_sky(&s->sim);
    HudInfo info = { .renderer = glr_renderer_short(),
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
                     .time = clock_time_of_day(sim_clock(&s->sim)),
                     .day_of_year = sim_clock(&s->sim)->day_of_year,
                     .sun_lux = sky->sun_lux * fmaxf(sky->sun_dir.z, 0),
                     .sky_lux = sky->sky_lux,
                     .moon_lux = sky->moon_lux * fmaxf(sky->moon_dir.z, 0) };
    hud_draw(&app->hud, app->ui.hud, &app->stats, &info);
    if (s->debug_layers & DEBUG_LAYER_WIND) {
        draw_wind_line(&app->hud, s);
    }
}

/* the wind at the hero in figures, over the top edge of the picture */
static void draw_wind_line(Grid *hud, const Scene *s) {
    static const char *const HEADINGS[] = { "E", "NE", "N", "NW", "W", "SW", "S", "SE" };
    const WindField *wind = &s->sim.wind;
    const Vec3 hero = s->sim.world.ents[s->marker].pos;
    float here_mps = vec2_len(wind_at_ref(wind, hero.x, hero.y));
    float eighths = atan2f(wind->mean_mps.y, wind->mean_mps.x) / (TAU_F / 8);
    char line[WIND_LINE_CHARS];
    snprintf(line, sizeof line,
             "WIND  mean %.1f m/s to the %s, %s   at her: %.1f at 10 m, %.1f at 2 m, %.1f at "
             "0.5 m   colours: blue 0, green 6, red 12 m/s   F3 speed",
             (double)vec2_len(wind->mean_mps), HEADINGS[(int32_t)floorf(eighths + 0.5f) & 7],
             wind->mean_is_held ? "held" : "changing", (double)here_mps,
             (double)(here_mps * wind_height_factor(2, WIND_ROUGHNESS_SHORT_GRASS_M)),
             (double)(here_mps * wind_height_factor(0.5f, WIND_ROUGHNESS_SHORT_GRASS_M)));
    int32_t col = (hud->cols - (int32_t)strlen(line)) / 2;
    grid_text(hud, (CellPos){ col, 0 }, line, HUD_GOOD);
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

/* the ground grid's state, under the F1 panel */
static void draw_ground_lines(App *app) {
    char line[GROUND_LINE_CHARS];
    const int32_t row = hud_panel_end_row(&app->hud) + 1;
    const GroundRect active = app->scene.sim.ground.active;
    const GroundDebug *debug = &app->scene.ground_debug;
    snprintf(
        line, sizeof line, "ground active x %.0f..%.0f y %.0f..%.0f m",
        (double)((float)active.ix0 * GROUND_CELL_M), (double)((float)active.ix1 * GROUND_CELL_M),
        (double)((float)active.iy0 * GROUND_CELL_M), (double)((float)active.iy1 * GROUND_CELL_M));
    grid_text(&app->hud, (CellPos){ 1, row }, line, GROUND_LINE_COLOUR);
    snprintf(line, sizeof line, "tiles woken %d  last slept %.1f game minutes", debug->wake_count,
             (double)debug->last_slept_s / 60);
    grid_text(&app->hud, (CellPos){ 1, row + 1 }, line, GROUND_LINE_COLOUR);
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
    if (!open_renderer(app, app->ui.settings.fullscreen ? WINDOW_FULLSCREEN : WINDOW_SHOWN)) {
        return 1;
    }
    double prev = platform_seconds();
    while (!input_frame_pressed(app->input, ACT_QUIT)) {
        double now = platform_seconds();
        window_frame(app, now - prev);
        prev = now;
    }
    ui_close(&app->ui);
    glr_shutdown();
    platform_close();
    return 0;
}

static void window_frame(App *app, double elapsed_s) {
    platform_poll(app->input);
    int32_t steps = ui_frame(&app->ui, app->input, &app->scene, elapsed_s);
    platform_set_fullscreen(app->ui.settings.fullscreen);
    app_run_steps(app, steps);
    app_draw(app, timestep_alpha(&app->ui.clock));
    int32_t w, h;
    platform_drawable_size(&w, &h);
    glr_set_window(w, h);
    app_submit(app);
    platform_swap();
    record_frame_stats(app);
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
    fprintf(
        stderr,
        "usage: game [--windowed] [--hud off|compact|full] [--view topdown|side] [--seed N]\n"
        "            [--headless --frames N --dump <frame>:<still.ppm> ...]\n"
        "            [--menu main|settings]   start with the pause menu open (for stills)\n"
        "            [--start DAY:HOUR]   the world begins on day 1..365 at that hour: 186:23.5\n"
        "            [--night dark|readable]\n"
        "            [--almanac DAY]   the sun and the moon through day 1..365 as a table\n"
        "            [--record <input.script> | --play <input.script>]\n"
        "settings: %s (key=value)\n",
        SETTINGS_PATH);
}
