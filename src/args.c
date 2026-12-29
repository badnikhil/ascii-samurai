#include "args.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "almanac.h"
#include "clock.h"
#include "look_tricks.h"

#define PLACE_OFF_MOST_M 200.0f /* --place: farther off is another place */
#define RAIN_MOST_MM_H 200      /* the hardest hour ever measured had 305 */
#define WIND_MOST_MPS 30.0f
#define SNOW_USUAL_C -1.5f
#define SETTING_LINE_CHARS 64

static bool is_setting(const char *key);
static const char **path_of(Args *a, const char *key);
static bool parse_hud_mode(const char *name, HudMode *out_mode);
static bool parse_menu_screen(const char *name, MenuScreen *out_screen);
static bool parse_frames(Args *a, const char *text);
static bool parse_almanac(Args *a, const char *text);
static bool parse_scene(Args *a, const char *name);
static bool parse_start(Args *a, const char *spec);
static bool parse_place(Args *a, const char *spec);
static bool parse_rain(Args *a, const char *text);
static bool parse_wind(Args *a, const char *spec);
static bool parse_snow(Args *a, const char *spec);
static bool parse_dump(Args *a, const char *spec);
static bool parse_orbit(Args *a, const char *spec);
static bool parse_turn(Args *a, const char *text);
static bool parse_tricks(Args *a, const char *names);
static bool parse_showcase(Args *a, const char *text);
static bool parse_quality(Args *a, const char *text);
static bool parse_budget(Args *a, const char *text);
static bool parse_between(const char *text, float least, float most, float *out);
static bool parse_take(Args *a, Ui *ui, const char *name);

/* the arguments that fill in Args and are more than a path */
static const struct {
    const char *key;
    bool (*parse)(Args *a, const char *value);
} VALUE_ARGS[] = {
    { "--frames", parse_frames },   { "--almanac", parse_almanac }, { "--scene", parse_scene },
    { "--start", parse_start },     { "--place", parse_place },     { "--rain", parse_rain },
    { "--dump", parse_dump },       { "--orbit", parse_orbit },     { "--turn", parse_turn },
    { "--look-off", parse_tricks }, { "--quality", parse_quality }, { "--budget", parse_budget },
    { "--snow", parse_snow },       { "--showcase", parse_showcase }, { "--wind", parse_wind },
};

bool args_parse(Args *a, Ui *ui, int argc, char **argv) {
    a->frames = 600;
    a->quality = -1;
    a->scene = scene_find("island");
    for (int i = 1; i < argc; i++) {
        const char *key = argv[i], *value = i + 1 < argc ? argv[i + 1] : NULL;
        if (!strcmp(key, "--headless")) {
            a->headless = true;
        } else if (!strcmp(key, "--costs")) {
            a->costs = true;
        } else if (!strcmp(key, "--storm")) {
            a->has_storm = true;
        } else if (!strcmp(key, "--rate")) {
            a->rate = true;
        } else if (!strcmp(key, "--debug")) {
            ui->hud = HUD_FULL;
            a->debug = true;
        } else if (!strcmp(key, "--windowed")) {
            ui->settings.fullscreen = false;
        } else if (value && args_parse_value(a, ui, key, value)) {
            i++;
        } else {
            return false;
        }
    }
    return !(a->record_path && a->play_path) && (a->headless || !a->wav_path);
}

void args_usage(FILE *out) {
    fprintf(
        out,
        "usage: game [--scene NAME] [--windowed] [--hud off|compact|full]\n"
        "            [--view topdown|side|world] [--seed N]\n"
        "            [--debug]   the F1 panel, the debug keys work, cuts leave their sweep\n"
        "            [--headless --frames N --dump <frame>:<still.ppm> ...]\n"
        "            [--menu main|settings]   start with the pause menu open (for stills)\n"
        "            [--start DAY:HOUR]   the world begins on day 1..365 at that hour: 186:23.5\n"
        "            [--place NAME[:EAST:NORTH]]   on the island: metres from its middle; "
        "village,\n"
        "                          pond, ford, beach, bamboo, shrine hill, forest, pass, north "
        "shore,\n"
        "                          waterfall (from its shore)\n"
        "            [--rain MM]   it rains so many mm an hour: 1 light, 4 steady, 20 a downpour\n"
        "                          (in frost none is seen)\n"
        "            [--storm]     a thunderstorm\n"
        "            [--wind EAST:NORTH]   it blows there, so many metres a second\n"
        "            [--snow MM[:DEGREES]]   snow lies, and so many mm of water fall an hour as\n"
        "                          snow: 0 none, 1 light, 4 thick; at -1.5 C, or as cold as said\n"
        "            [--night dark|readable]\n"
        "            [--orbit YAW:PITCH:DISTANCE]   the world view's camera, degrees and metres\n"
        "            [--turn DEG]   and it goes round her, degrees a second\n"
        "            [--detail auto|full|light]   work for the graphics card in the world view\n"
        "            [--look-off NAME,...]   leave out layers of the world view\n"
        "            [--showcase N]   the graphics one by one (key N), from step N on: 1 is plain\n"
        "            [--quality 0..1]   hold the work for effects there: 1 all, 0 the least\n"
        "            [--budget MS]   or let them save until a picture takes no longer than that\n"
        "            [--costs]   with --headless and --dump: ms for each layer of the world view\n"
        "            [--rate]   with --headless and --dump: pictures a second, as in a window at "
        "144\n"
        "            [--film PATH]   with --headless: every frame as a PPM, one after the other\n"
        "            [--wav PATH]   with --headless: all that is heard, as a sound file\n"
        "            [--take NAME]   the game plays assets/takes/NAME.take by itself, in its own\n"
        "                          scene, size and length; what comes after it may change them\n"
        "            [--almanac DAY]   the sun and the moon through day 1..365 as a table\n"
        "            [--record <input.script> | --play <input.script>]\n"
        "settings: %s (key=value)\n"
        "scenes:\n",
        SETTINGS_PATH);
    for (int32_t i = 0; i < scene_count(); i++) {
        fprintf(out, "    %-10s %s\n", scene_at(i)->name, scene_at(i)->summary);
    }
}

bool args_parse_value(Args *a, Ui *ui, const char *key, const char *value) {
    if (is_setting(key)) {
        char line[SETTING_LINE_CHARS];
        snprintf(line, sizeof line, "%s=%s", key + strlen("--"), value);
        return settings_parse_line(&ui->settings, line);
    }
    if (!strcmp(key, "--hud")) {
        return parse_hud_mode(value, &ui->hud);
    }
    if (!strcmp(key, "--menu")) {
        return parse_menu_screen(value, &ui->menu.screen);
    }
    if (!strcmp(key, "--take")) {
        return parse_take(a, ui, value);
    }
    const char **path = path_of(a, key);
    if (path) {
        *path = value;
        return true;
    }
    for (size_t i = 0; i < sizeof VALUE_ARGS / sizeof VALUE_ARGS[0]; i++) {
        if (!strcmp(key, VALUE_ARGS[i].key)) {
            return VALUE_ARGS[i].parse(a, value);
        }
    }
    return false;
}

/* a row of the settings, for this run */
static bool is_setting(const char *key) {
    static const char *const KEYS[] = {
        "--view",      "--seed",        "--night",      "--detail",    "--blow_dim",
        "--blow_slow", "--camera_near", "--camera_far", "--blow_kick", "--hat",
        "--depth_of_field", "--motion_blur",
    };
    for (size_t i = 0; i < sizeof KEYS / sizeof KEYS[0]; i++) {
        if (!strcmp(key, KEYS[i])) {
            return true;
        }
    }
    return false;
}

/* where the argument's path is kept; NULL when it takes none */
static const char **path_of(Args *a, const char *key) {
    return !strcmp(key, "--film")     ? &a->film_path
           : !strcmp(key, "--wav")    ? &a->wav_path
           : !strcmp(key, "--record") ? &a->record_path
           : !strcmp(key, "--play")   ? &a->play_path
                                      : NULL;
}

/* 1 at least: the summary of a run divides by it */
static bool parse_frames(Args *a, const char *text) {
    char *end;
    const long frames = strtol(text, &end, 10);
    if (end == text || *end != '\0' || frames < 1 || frames > INT32_MAX) {
        return false;
    }
    a->frames = (int32_t)frames;
    return true;
}

static bool parse_almanac(Args *a, const char *text) {
    char *end;
    long day = strtol(text, &end, 10);
    a->almanac_day = (int32_t)day;
    return *end == '\0' && day >= 1 && day <= ALMANAC_LAST_DAY;
}

static bool parse_showcase(Args *a, const char *text) {
    return showcase_begin(&a->showcase, atoi(text));
}

static bool parse_quality(Args *a, const char *text) {
    return parse_between(text, 0, 1, &a->quality);
}

static bool parse_budget(Args *a, const char *text) {
    return parse_between(text, 0.1f, 1000, &a->budget_ms);
}

static bool parse_between(const char *text, float least, float most, float *out) {
    char *end;
    *out = strtof(text, &end);
    return end != text && *end == '\0' && *out >= least && *out <= most;
}

static bool parse_turn(Args *a, const char *text) {
    a->turn_deg_per_s = strtof(text, NULL);
    return true;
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

static bool parse_scene(Args *a, const char *name) {
    a->scene = scene_find(name);
    if (!a->scene) {
        fprintf(stderr, "main: there is no scene \"%s\"\n", name);
    }
    return a->scene != NULL;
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

/* "<east>:<north>" */
static bool parse_wind(Args *a, const char *spec) {
    char *end;
    a->wind_mps.x = strtof(spec, &end);
    const bool has_east = end != spec && *end == ':';
    const char *north = has_east ? end + 1 : spec;
    a->wind_mps.y = strtof(north, &end);
    a->has_wind = has_east && end != north && *end == '\0' &&
                  vec2_len(a->wind_mps) <= WIND_MOST_MPS; /* also refuses what is no number */
    return a->has_wind;
}

/* "<mm/h>" or "<mm/h>:<degrees>" */
static bool parse_snow(Args *a, const char *spec) {
    char *end;
    a->snow_mm_h = strtof(spec, &end);
    a->snow_c = SNOW_USUAL_C;
    if (end != spec && *end == ':') {
        spec = end + 1;
        a->snow_c = strtof(spec, &end);
    }
    a->has_snow = end != spec && *end == '\0' && a->snow_mm_h >= 0 &&
                  a->snow_mm_h <= SNOW_MOST_MM_H && a->snow_c >= SNOW_COLDEST_C &&
                  a->snow_c <= ATMOSPHERE_SNOW_BELOW_C;
    return a->has_snow;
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

/* "<yaw>:<pitch>:<distance>": degrees counter-clockwise from east, 1 to 89 degrees down or -1 to
 * -80 up, metres */
static bool parse_orbit(Args *a, const char *spec) {
    a->has_orbit = sscanf(spec, "%f:%f:%f", &a->yaw_deg, &a->pitch_deg, &a->distance_m) == 3 &&
                   isfinite(a->yaw_deg) && fabsf(a->pitch_deg) >= 1 && a->pitch_deg >= -80 &&
                   a->pitch_deg <= 89 && a->distance_m >= 1 && a->distance_m <= 1000;
    return a->has_orbit;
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

/* the scene, the picture and the length are those of the take */
static bool parse_take(Args *a, Ui *ui, const char *name) {
    if (!take_load(&a->take, name)) {
        return false;
    }
    const Take *take = &a->take;
    a->has_take = true;
    a->scene = scene_find(take->scene);
    a->frames = (int32_t)(take->length_s * SIM_HZ);
    ui->hud = HUD_OFF;
    ui->settings.view = VIEW_WORLD;
    ui->settings.seed = (uint32_t)take->seed;
    ui->settings.fb_w = take->picture_w;
    ui->settings.fb_h = take->picture_h;
    if (take->is_sharp) {
        ui->settings.depth_of_field = ui->settings.motion_blur = false;
    }
    return a->frames > 0;
}
