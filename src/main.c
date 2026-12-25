/* main: settings + arguments, start-up wiring, the fixed 60 Hz loop with render
 * interpolation, the debug HUD, the pause menu, headless runs with PPM stills. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "almanac.h"
#include "celestial.h"
#include "glr.h"
#include "hearing.h"
#include "hud.h"
#include "input_script.h"
#include "look_scene.h"
#include "nature.h"
#include "platform.h"
#include "scene.h"
#include "scene_panel.h"
#include "settings.h"
#include "sound.h"
#include "stopwatch.h"
#include "ui.h"
#include "view_layers.h"
#include "wav.h"

#define FRAMES_TO_SETTLE 20
#define SETTINGS_PATH "settings.cfg"
#define MAX_DUMPS 16
#define PLACE_OFF_MOST_M 200.0f /* --place: farther off is another place */
#define RAIN_MOST_MM_H 200 /* the hardest hour ever measured had 305 */
#define DEG (PI_F / 180)
#define STEP_SOUND_FRAMES (SOUND_HZ / SIM_HZ)
#define PATH_CHARS 64
#define SCRIPT_MAX_STEPS (30 * 60 * SIM_HZ) /* half an hour of play, about 14 MB */
#define HUD_CELL_W 12 /* the HUD reads better at the larger atlas size on 1920x1080 */
#define HUD_CELL_H 24
/* a smaller picture halves the HUD cells, or the panels do not fit */
#define HUD_FULL_CELL_MIN_FB_W 960
#define HUD_FULL_CELL_MIN_FB_H 540

typedef struct {
    bool headless;
    bool debug;            /* the debug keys work */
    const SceneDef *scene; /* parse_args: the island unless --scene names another */
    int32_t frames;
    int32_t almanac_day; /* --almanac: print that day's sun and moon and exit; 0 = not asked */
    int32_t start_day;   /* --start: the calendar day and hour the world begins at; 0 = not asked */
    double start_hour;
    bool has_place; /* --place: she starts there */
    PlaceKind place;
    bool is_at_fall; /* that place is the waterfall, which not every seed has */
    Vec2 off_place_m;
    bool has_rain; /* --rain: so much of it is held */
    float rain_mm_h;
    int32_t ndump, dump_frame[MAX_DUMPS];
    const char *dump_path[MAX_DUMPS];
    const char *record_path, *play_path; /* input scripts; at most one of the two */
    bool has_orbit;                      /* --orbit: the world view's camera, held where it is */
    float yaw_deg, pitch_deg, distance_m;
    float turn_deg_per_s;  /* --turn: and it goes round her */
    uint32_t tricks_off;   /* --look-off */
    const char *film_path; /* --film: every frame, one PPM after the other */
    const char *wav_path;  /* --wav: all that is heard */
} Args;

typedef struct {
    Ui ui; /* with the settings */
    Args args;
    Atlas world_atlas, fine_atlas, hero_atlas, hud_atlas;
    ViewOut out;
    Grid hud;
    Scene scene;
    InputState *input;
    InputScript script; /* the steps being recorded or played */
    HudStats stats;
    LookScene look; /* the picture of the world view */
    Hearing hearing;
    Nature nature;
    SoundStep heard; /* in the last step */
    bool is_hushed;  /* paused, or another window has the keyboard */
    Sound sound;     /* its mixing side belongs to the sound card's thread */
    double ms_step, ms_draw, ms_submit;
    double frame_start_s;
} App;

static bool parse_args(App *app, int argc, char **argv);
static bool parse_value_arg(App *app, const char *key, const char *value);
static bool parse_dump(Args *a, const char *spec);
static bool parse_start(Args *a, const char *spec);
static bool parse_scene(Args *a, const char *name);
static bool parse_place(Args *a, const char *spec);
static bool parse_rain(Args *a, const char *text);
static bool parse_orbit(Args *a, const char *spec);
static bool parse_tricks(Args *a, const char *names);
static void hold_orbit(App *app, int32_t frame);
static bool film_frame(FILE *film);
static void use_baked_cell_size(Settings *s);
static bool app_init(App *app);
static void app_free(App *app);
static bool go_to_wanted_place(App *app);
static GlrFrame app_frame(const App *app);
static bool open_renderer(App *app, WindowMode mode);
static void app_run_steps(App *app, int32_t steps);
static void app_hear(App *app);
static void app_hush(App *app);
static float loudness_of(const App *app);
static void mix_for_card(void *sound, float *out_stereo, int32_t frames);
static void app_step_built_in_script(App *app);
static bool save_recording(const App *app);
static void app_draw(App *app, float alpha);
static void app_submit(App *app);
static void draw_hud(App *app);
static bool parse_hud_mode(const char *name, HudMode *out_mode);
static void record_frame_stats(App *app);
static int run_headless(App *app);
static void print_sim_summary(const Sim *sim);
static void print_frame_times(float *cpu_ms, float *gpu_ms, float *both, int32_t frames);
static void print_times(float *ms, int32_t count);
static int smaller_first(const void *a, const void *b);
static int run_window(App *app);
static void window_frame(App *app, double elapsed_s);
static bool parse_menu_screen(const char *name, MenuScreen *out_screen);
static void usage(FILE *out);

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
        usage(stderr);
        free(app);
        return 2;
    }
    if (!app->args.headless) { /* stills and tests keep the card they were given */
        platform_prefer_nvidia(PLATFORM_NVIDIA_DRIVER);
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
    a->scene = scene_find("island");
    for (int i = 1; i < argc; i++) {
        const char *key = argv[i], *value = i + 1 < argc ? argv[i + 1] : NULL;
        if (!strcmp(key, "--headless")) {
            a->headless = true;
        } else if (!strcmp(key, "--debug")) {
            app->ui.hud = HUD_FULL;
            a->debug = true;
        } else if (!strcmp(key, "--windowed")) {
            s->fullscreen = false;
        } else if (value && parse_value_arg(app, key, value)) {
            i++;
        } else {
            return false;
        }
    }
    return !(a->record_path && a->play_path) && (a->headless || !a->wav_path);
}

/* the arguments that take a value; false when the key is unknown or the value is bad */
static bool parse_value_arg(App *app, const char *key, const char *value) {
    Args *a = &app->args;
    Settings *s = &app->ui.settings;
    if (!strcmp(key, "--view") || !strcmp(key, "--seed") || !strcmp(key, "--night") ||
        !strcmp(key, "--detail") || !strcmp(key, "--blow_dim") || !strcmp(key, "--blow_slow")) {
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
    if (!strcmp(key, "--scene")) {
        return parse_scene(a, value);
    }
    if (!strcmp(key, "--start")) {
        return parse_start(a, value);
    }
    if (!strcmp(key, "--place")) {
        return parse_place(a, value);
    }
    if (!strcmp(key, "--rain")) {
        return parse_rain(a, value);
    }
    if (!strcmp(key, "--dump")) {
        return parse_dump(a, value);
    }
    if (!strcmp(key, "--orbit")) {
        return parse_orbit(a, value);
    }
    if (!strcmp(key, "--turn")) {
        a->turn_deg_per_s = strtof(value, NULL);
        return true;
    }
    if (!strcmp(key, "--look-off")) {
        return parse_tricks(a, value);
    }
    if (!strcmp(key, "--film")) {
        a->film_path = value;
        return true;
    }
    if (!strcmp(key, "--wav")) {
        a->wav_path = value;
        return true;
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

static bool parse_tricks(Args *a, const char *names) {
    if (look_tricks_parse(names, &a->tricks_off)) {
        return true;
    }
    fprintf(stderr, "--look-off %s: the names are", names);
    for (int32_t i = 0; i < LOOK_TRICK_COUNT; i++) {
        fprintf(stderr, " %s", look_trick_name(i));
    }
    fputc('\n', stderr);
    return false;
}

/* "<yaw>:<pitch>:<distance>": degrees counter-clockwise from east, 1 to 89 degrees down, metres */
static bool parse_orbit(Args *a, const char *spec) {
    a->has_orbit = sscanf(spec, "%f:%f:%f", &a->yaw_deg, &a->pitch_deg, &a->distance_m) == 3 &&
                   isfinite(a->yaw_deg) && a->pitch_deg >= 1 && a->pitch_deg <= 89 &&
                   a->distance_m >= 1 && a->distance_m <= 1000;
    return a->has_orbit;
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

/* "<name>" or "<name>:<east>:<north>": metres from the middle of the place */
static bool parse_place(Args *a, const char *spec) {
    static const char FALL[] = "waterfall";
    const size_t length = strcspn(spec, ":");
    const char *off = spec + length;
    a->is_at_fall = length == strlen(FALL) && !strncmp(FALL, spec, length);
    a->has_place = a->is_at_fall;
    for (int32_t i = 0; i < PLACE_COUNT; i++) {
        if (strlen(PLACE_NAMES[i]) == length && !strncmp(PLACE_NAMES[i], spec, length)) {
            a->place = (PlaceKind)i;
            a->has_place = true;
        }
    }
    Vec2 *by = &a->off_place_m;
    int end = 0;
    const bool is_off = sscanf(off, ":%f:%f%n", &by->x, &by->y, &end) == 2 && off[end] == '\0' &&
                        fabsf(by->x) <= PLACE_OFF_MOST_M && fabsf(by->y) <= PLACE_OFF_MOST_M;
    return a->has_place && (*off == '\0' || is_off);
}

static bool parse_rain(Args *a, const char *text) {
    char *end;
    a->rain_mm_h = strtof(text, &end);
    a->has_rain =
        end != text && *end == '\0' && a->rain_mm_h >= 0 && a->rain_mm_h <= RAIN_MOST_MM_H;
    return a->has_rain;
}

static bool parse_scene(Args *a, const char *name) {
    a->scene = scene_find(name);
    if (!a->scene) {
        fprintf(stderr, "main: there is no scene \"%s\"\n", name);
    }
    return a->scene != NULL;
}

/* Glyphs exist for a few cell sizes only; with any other one the game starts at the default. */
static void use_baked_cell_size(Settings *s) {
    if (atlas_is_baked(s->cell_w, s->cell_h) &&
        atlas_is_baked(s->cell_w / FINE_SCALE, s->cell_h / FINE_SCALE) &&
        atlas_is_baked(s->cell_w / HERO_SCALE, s->cell_h / HERO_SCALE)) {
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
    atlas_path(s->cell_w / HERO_SCALE, s->cell_h / HERO_SCALE, path, sizeof path);
    if (!atlas_load(&app->hero_atlas, path)) {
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
    bool small = s->fb_w < HUD_FULL_CELL_MIN_FB_W || s->fb_h < HUD_FULL_CELL_MIN_FB_H;
    int32_t hud_w = small ? HUD_CELL_W / 2 : HUD_CELL_W;
    int32_t hud_h = small ? HUD_CELL_H / 2 : HUD_CELL_H;
    atlas_path(hud_w, hud_h, path, sizeof path);
    if (!atlas_load(&app->hud_atlas, path) ||
        !grid_init(&app->hud, s->fb_w / hud_w, s->fb_h / hud_h)) {
        goto fail;
    }
    if (!look_scene_init(&app->look)) {
        goto fail;
    }
    app->look.tricks_off = app->args.tricks_off;
    app->ui.no_slow_time = app->args.tricks_off & LOOK_BLOW;
    hud_stats_init(&app->stats);
    SceneConfig scene_config = { .def = app->args.scene,
                                 .sim = { .seed = s->seed, .rain_pct = s->rain_pct },
                                 .view = s->view,
                                 .cells_per_metre = s->cells_per_metre };
    if (!scene_init(&app->scene, &scene_config)) {
        goto fail;
    }
    if (app->args.debug) {
        app->scene.debug_layers |= DEBUG_LAYER_SWEEPS;
    }
    scene_set_look_ahead(&app->scene, s->look_ahead_pct);
    sim_set_hero_pace(&app->scene.sim, s->hero_pace);
    if (app->args.has_place && !go_to_wanted_place(app)) {
        fprintf(stderr, "main: the scene \"%s\" with seed %u has no such --place\n",
                app->scene.def->name, (unsigned)s->seed);
        goto fail;
    }
    if (app->args.start_day) { /* wins over the day and hour of the scene */
        scene_start_at(&app->scene, app->args.start_day, app->args.start_hour * CLOCK_HOUR_S);
    }
    if (app->args.has_rain) {
        scene_hold_rain(&app->scene, app->args.rain_mm_h);
    }
    hearing_init(&app->hearing, &app->scene.sim);
    nature_init(&app->nature, &app->scene.sim);
    sound_init(&app->sound, s->seed);
    return true;
fail:
    app_free(app);
    return false;
}

static bool go_to_wanted_place(App *app) {
    const Args *a = &app->args;
    return a->is_at_fall ? scene_go_to_fall(&app->scene, a->off_place_m)
                         : scene_go_to(&app->scene, a->place, a->off_place_m);
}

static void app_free(App *app) {
    scene_shutdown(&app->scene);
    look_scene_shutdown(&app->look);
    input_script_shutdown(&app->script);
    input_destroy(app->input);
    view_out_free(&app->out);
    grid_free(&app->hud);
    atlas_free(&app->hud_atlas);
    atlas_free(&app->world_atlas);
    atlas_free(&app->fine_atlas);
    atlas_free(&app->hero_atlas);
}

/* the layers glr composites, bottom first: the world, the figures and the sky, then the HUD
 * overlay, which carries the pause menu too and darkens the world while it is open */
static GlrFrame app_frame(const App *app) {
    GlrFrame f = { 0 };
    view_out_push_layers(
        &app->out, (ViewAtlases){ &app->world_atlas, &app->fine_atlas, &app->hero_atlas }, &f);
    glr_frame_push(&f, &app->hud, &app->hud_atlas, (Vec2){ 0, 0 }, true);
    f.layers[f.count - 1].dim_below = ui_world_dim(&app->ui);
    f.lit = true;
    f.grade = scene_grade(&app->scene, app->ui.settings.night);
    f.look = scene_is_world_view(&app->scene) ? &app->look : NULL;
    return f;
}

static bool open_renderer(App *app, WindowMode mode) {
    const Settings *s = &app->ui.settings;
    PlatformConfig pc = { s->fb_w, s->fb_h, mode };
    GlrConfig gc = { s->fb_w, s->fb_h, mode == WINDOW_HIDDEN, s->detail };
    GlrFrame layout = app_frame(app);
    if (!platform_open(pc)) {
        return false;
    }
    if (!glr_init(platform_gl_proc, gc, &layout)) {
        platform_close();
        return false;
    }
    if (!glr_has_look()) {
        scene_give_up_world_view(&app->scene);
    }
    return true;
}

/* the steps of a window frame, or of a headless frame that plays a script */
static void app_run_steps(App *app, int32_t steps) {
    if (steps == 0) {
        return;
    }
    double t0 = platform_seconds();
    for (int32_t i = 0; i < steps; i++) {
        scene_run_steps(&app->scene, app->input, 1);
        app_hear(app);
    }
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
    app_hear(app);
    app->ms_step = (platform_seconds() - t0) * MS_PER_S;
}

static void app_hear(App *app) {
    /* the flat views do not show what the scene painted on its ground */
    const HearingFrom from = { &app->scene.sim, scene_screen_right(&app->scene),
                               scene_is_world_view(&app->scene) ? app->scene.def->paved_at : NULL };
    hearing_step(&app->hearing, &from, &app->heard);
    app->heard.loudness = loudness_of(app);
    nature_hear(&app->nature, &from, &app->heard);
    sound_post(&app->sound, &app->heard); /* lost where nobody listens */
}

/* no step runs, or nobody looks: what goes on fades out */
static void app_hush(App *app) {
    app->heard.loudness = 0;
    app->heard.strike_count = 0;
    sound_post(&app->sound, &app->heard);
}

/* squared: half of the way sounds about half as loud */
static float loudness_of(const App *app) {
    const Settings *s = &app->ui.settings;
    const float part = (float)s->volume_pct / 100;
    return s->sound && !app->is_hushed ? part * part : 0;
}

static void mix_for_card(void *sound, float *out_stereo, int32_t frames) {
    sound_mix(sound, out_stereo, frames);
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
    if (scene_is_world_view(&app->scene)) {
        const Settings *s = &app->ui.settings;
        const LookFrom from = { &app->scene.sim,
                                &app->scene.orbit,
                                &app->scene.eye,
                                s->night,
                                alpha,
                                (float)s->fb_w / (float)s->fb_h,
                                app->scene.def->dress };
        look_scene_collect(&app->look, &from);
        look_blow_collect(&app->look, &app->scene.blow, &app->scene.sim, s->blow_dim);
    }
    draw_hud(app);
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
    HudInfo info = { .renderer = glr_renderer_short(),
                     .gl_version = glr_gl_version(),
                     .display_period_ms = (float)MS_PER_S / (float)platform_display_hz(),
                     .pace = debug_pace_name(&app->ui.pace) };
    if (app->ui.hud == HUD_FULL) {
        scene_panel_info(&app->scene, &info);
        if (app->args.debug) {
            scene_panel_keys(app->scene.def, &info);
        }
    }
    hud_draw(&app->hud, app->ui.hud, &app->stats, &info);
    if (app->scene.def->debug_layers & DEBUG_LAYER_WIND) {
        scene_panel_wind_line(&app->scene, &app->hud);
    }
    if (app->scene.map) {
        scene_panel_map(&app->scene, &app->out, &app->hud);
    }
    if (app->scene.def->debug_layers & DEBUG_LAYER_WEATHER) {
        scene_panel_weather_line(&app->scene, &app->hud);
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
    bool need_gl = a->ndump > 0 || a->film_path;
    if (need_gl && !open_renderer(app, WINDOW_HIDDEN)) {
        return 1;
    }
    FILE *film = a->film_path ? fopen(a->film_path, "wb") : NULL;
    if (a->film_path && !film) {
        fprintf(stderr, "main: cannot write %s\n", a->film_path);
        return 1;
    }
    const int32_t room = a->frames > 0 ? a->frames : 1;
    float *gpu_ms = calloc((size_t)room * 3, sizeof *gpu_ms);
    if (!gpu_ms) {
        return 1;
    }
    Wav wav = { 0 };
    if (a->wav_path && !wav_open(&wav, a->wav_path)) {
        free(gpu_ms);
        return 1;
    }
    float *cpu_ms = gpu_ms + room, *both_ms = cpu_ms + room;
    double t0 = platform_seconds(), sum_step = 0, sum_draw = 0;
    float shown = 1; /* of the last step: all of it, but in a film whose time runs slower */
    for (int32_t f = 0; f < a->frames; f++) {
        shown += film ? ui_pace(&app->ui, &app->scene) : 1;
        if (shown > 1) {
            shown -= 1;
            if (a->play_path) {
                app_run_steps(app, 1);
            } else {
                app_step_built_in_script(app);
            }
        }
        if (wav.file) {
            float stereo[STEP_SOUND_FRAMES * SOUND_CHANNELS];
            sound_mix(&app->sound, stereo, STEP_SOUND_FRAMES);
            wav_write(&wav, stereo, STEP_SOUND_FRAMES);
        }
        hold_orbit(app, f);
        app_draw(app, shown);
        if (need_gl) {
            app_submit(app);
            glr_finish(); /* no swap here: finish so the GPU timer and the still are complete */
        }
        if (film && !film_frame(film)) {
            return 1;
        }
        record_frame_stats(app);
        gpu_ms[f] = glr_gpu_ms();
        cpu_ms[f] = (float)(app->ms_step + app->ms_draw + app->ms_submit);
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
    printf("%d steps in %.2f s: cpu step %.3f ms, draw %.3f ms; grid hash %08x\n", a->frames,
           platform_seconds() - t0, sum_step / a->frames, sum_draw / a->frames,
           view_out_hash(&app->out));
    print_sim_summary(&app->scene.sim);
    if (need_gl) {
        print_frame_times(cpu_ms, gpu_ms, both_ms, a->frames);
    }
    free(gpu_ms);
    if (film) {
        fclose(film);
    }
    const bool wav_is_whole = !wav.file || wav_close(&wav, a->wav_path);
    if (need_gl) {
        glr_shutdown();
        platform_close();
    }
    return wav_is_whole ? 0 : 1;
}

static bool film_frame(FILE *film) {
    const bool ok = glr_write_ppm(film);
    if (!ok) {
        fprintf(stderr, "main: the film stopped\n");
    }
    return ok;
}

/* the camera where the arguments put it, whatever the script does */
static void hold_orbit(App *app, int32_t frame) {
    const Args *a = &app->args;
    Orbit *orbit = &app->scene.orbit;
    if (!a->has_orbit) {
        return;
    }
    const float turned_deg = a->turn_deg_per_s * (float)frame * SIM_DT_S;
    orbit->yaw_rad = remainderf((a->yaw_deg + turned_deg) * DEG, TAU_F);
    orbit->held_pitch = a->pitch_deg * DEG;
    orbit->distance_m = orbit->prev_distance_m = orbit->wanted_m = a->distance_m;
}

/* The sim knows no view: without --play the same seed and frame count print the same line in every
 * view. A script holds the keys, and the world view turns them to its camera: it gives the same run
 * only in the view it was made in. */
static void print_sim_summary(const Sim *sim) {
    const SimClock *clock = sim_clock(sim);
    ClockTime time = clock_time_of_day(clock);
    printf("sim: seed %u, step %u, %.2f s simulated, clock %02d:%02d:%02d day %d year %d, "
           "sim hash %08x\n",
           sim_seed(sim), sim_step_count(sim), sim_time_s(sim), time.hour, time.minute, time.second,
           clock->day_of_year, clock->year, sim_hash(sim));
}

/* Sorts them. Both together = as if the processor waited for the card, which it does not: the most
 * a frame can take. The first frames, in which the drivers still set up, do not count. */
static void print_frame_times(float *cpu_ms, float *gpu_ms, float *both, int32_t frames) {
    const int32_t skip = frames > 4 * FRAMES_TO_SETTLE ? FRAMES_TO_SETTLE : 0,
                  count = frames - skip;
    if (count < 1) {
        return;
    }
    for (int32_t i = skip; i < frames; i++) {
        both[i] = cpu_ms[i] + gpu_ms[i];
    }
    printf("gpu on %s: ", glr_renderer_short());
    print_times(gpu_ms + skip, count);
    printf("cpu, step to submit: ");
    print_times(cpu_ms + skip, count);
    printf("together: ");
    print_times(both + skip, count);
}

static void print_times(float *ms, int32_t count) {
    qsort(ms, (size_t)count, sizeof *ms, smaller_first);
    printf("half of the frames within %.2f ms, 99 of 100 within %.2f ms\n", (double)ms[count / 2],
           (double)ms[(count - 1) * 99 / 100]);
}

static int smaller_first(const void *a, const void *b) {
    const float x = *(const float *)a, y = *(const float *)b;
    return (x > y) - (x < y);
}

static int run_window(App *app) {
    if (!open_renderer(app, app->ui.settings.fullscreen ? WINDOW_FULLSCREEN : WINDOW_SHOWN)) {
        return 1;
    }
    platform_open_sound(mix_for_card, &app->sound);
    hold_orbit(app, 0); /* where it starts: he can turn and zoom from there */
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
    platform_show_pointer(menu_is_open(&app->ui.menu));
    app->is_hushed = ui_is_paused(&app->ui) || !platform_has_focus();
    app_run_steps(app, steps);
    if (app->is_hushed) {
        app_hush(app);
    }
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

static void usage(FILE *out) {
    fprintf(
        out,
        "usage: game [--scene NAME] [--windowed] [--hud off|compact|full]\n"
        "            [--view topdown|side|world] [--seed N]\n"
        "            [--debug]   the F1 panel, the debug keys work, cuts leave their sweep\n"
        "            [--headless --frames N --dump <frame>:<still.ppm> ...]\n"
        "            [--menu main|settings]   start with the pause menu open (for stills)\n"
        "            [--start DAY:HOUR]   the world begins on day 1..365 at that hour: 186:23.5\n"
        "            [--place NAME[:EAST:NORTH]]   on the island: metres from its middle; village,\n"
        "                          pond, ford, beach, bamboo, shrine hill, forest, pass, north shore,\n"
        "                          waterfall (from its shore)\n"
        "            [--rain MM]   it rains so many mm an hour: 1 light, 4 steady, 20 a downpour\n"
        "                          (in frost none is seen)\n"
        "            [--night dark|readable]\n"
        "            [--orbit YAW:PITCH:DISTANCE]   the world view's camera, degrees and metres\n"
        "            [--turn DEG]   and it goes round her, degrees a second\n"
        "            [--detail auto|full|light]   work for the graphics card in the world view\n"
        "            [--look-off NAME,...]   leave out layers of the world view\n"
        "            [--film PATH]   with --headless: every frame as a PPM, one after the other\n"
        "            [--wav PATH]   with --headless: all that is heard, as a sound file\n"
        "            [--almanac DAY]   the sun and the moon through day 1..365 as a table\n"
        "            [--record <input.script> | --play <input.script>]\n"
        "settings: %s (key=value)\n"
        "scenes:\n",
        SETTINGS_PATH);
    for (int32_t i = 0; i < scene_count(); i++) {
        fprintf(out, "    %-10s %s\n", scene_at(i)->name, scene_at(i)->summary);
    }
}
