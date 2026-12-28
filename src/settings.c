#include "settings.h"

#include <assert.h>
#include <errno.h>
#include <math.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

#include "replace_file.h"
#include "setting_value.h"
#include "text_span.h"

#define COMMENT_CHAR '#'
#define FILE_MAX_BYTES (1 << 20) /* far above any settings file; a bigger one is not read */
#define WARNINGS_SHOWN_MAX 20    /* a junk file has one problem per line */
#define KEY_SETTING_CHARS 32     /* "key_<action>" */
#define KEY_LIST_CHARS 1024      /* room for the name of every key there is */
#define CELL_PX_STEP 2           /* view.h FINE_SCALE: the figure grid halves each cell */

/* clang-format off */
static const SettingRow ROWS[] = {
    { "fb_width",        SETTING_INT,   offsetof(Settings, fb_w),            "1920",
      .label = "screen width, pixels", .min = 320, .max = 7680 },
    { "fb_height",       SETTING_INT,   offsetof(Settings, fb_h),            "1080",
      .label = "screen height, pixels", .min = 200, .max = 4320 },
    { "cell_width",      SETTING_INT,   offsetof(Settings, cell_w),          "6",
      .label = "world cell width, pixels; make atlas bakes 6x12 and 12x24 cells",
      .min = 2, .max = 64, .step = CELL_PX_STEP },
    { "cell_height",     SETTING_INT,   offsetof(Settings, cell_h),          "12",
      .label = "world cell height, pixels: twice the width",
      .min = 4, .max = 128, .step = CELL_PX_STEP },
    { "cells_per_metre", SETTING_FLOAT, offsetof(Settings, cells_per_metre), "16",
      .label = "zoom", .min = 1, .max = 64,
      .menu = SETTING_LIVE, .menu_step = 4 },
    { "fullscreen",      SETTING_BOOL,  offsetof(Settings, fullscreen),      "1",
      .label = "fullscreen", .menu = SETTING_LIVE },
    { "view",            SETTING_ENUM,  offsetof(Settings, view),            "topdown",
      .label = "view", .words = "topdown|side|world", .menu_words = "top-down|side|3D",
      .menu = SETTING_LIVE },
    { "night",           SETTING_ENUM,  offsetof(Settings, night),           "dark",
      .label = "nights", .words = "dark|readable", .menu = SETTING_LIVE },
    { "look_ahead",      SETTING_INT,   offsetof(Settings, look_ahead_pct),  "10",
      .label = "look ahead when running", .min = 0, .max = 20,
      .menu = SETTING_LIVE, .menu_step = 5 },
    { "walk_speed",      SETTING_FLOAT, offsetof(Settings, hero_pace.walk_mps),   "1.35",
      .label = "walking, m/s", .min = 0.5, .max = 2, .menu = SETTING_LIVE, .menu_step = 0.15 },
    { "run_speed",       SETTING_FLOAT, offsetof(Settings, hero_pace.run_mps),    "4.5",
      .label = "running, m/s", .min = 2.5, .max = 7, .menu = SETTING_LIVE, .menu_step = 0.5 },
    { "sprint_speed",    SETTING_FLOAT, offsetof(Settings, hero_pace.sprint_mps), "6.5",
      .label = "sprinting, m/s", .min = 2.5, .max = 7, .menu = SETTING_LIVE, .menu_step = 0.5 },
    { "turn_time",       SETTING_FLOAT, offsetof(Settings, hero_pace.turn_about_s), "0.55",
      .label = "turning about, s; 0: at once", .min = 0, .max = 1, .menu = SETTING_LIVE,
      .menu_step = 0.05 },
    { "flash_way",       SETTING_FLOAT, offsetof(Settings, flash.way_m),     "3.2",
      .label = "flash step, m; 0: none", .min = 0, .max = 6, .menu = SETTING_LIVE,
      .menu_step = 0.4 },
    { "flash_rest",      SETTING_FLOAT, offsetof(Settings, flash.rest_s),    "0.6",
      .label = "between two flash steps, s", .min = 0.2, .max = 5, .menu = SETTING_LIVE,
      .menu_step = 0.2 },
    { "seed",            SETTING_INT,   offsetof(Settings, seed),            "7",
      .label = "world seed", .min = 0, .max = INT32_MAX,
      .menu = SETTING_RESTART, .menu_step = 1 },
    { "rain",            SETTING_INT,   offsetof(Settings, rain_pct),        "100",
      .label = "how often it rains, % of Kyoto", .min = 0, .max = 200,
      .menu = SETTING_LIVE, .menu_step = 25 },
    { "hat",             SETTING_BOOL,  offsetof(Settings, hat),             "1",
      .label = "3D: she wears her hat", .menu = SETTING_LIVE },
    { "depth_of_field",  SETTING_BOOL,  offsetof(Settings, depth_of_field),  "1",
      .label = "3D: depth of field", .menu = SETTING_LIVE },
    { "motion_blur",     SETTING_BOOL,  offsetof(Settings, motion_blur),     "1",
      .label = "3D: motion blur", .menu = SETTING_LIVE },
    { "soft_lightning",  SETTING_BOOL,  offsetof(Settings, soft_lightning),  "0",
      .label = "3D: soft lightning, no flash", .menu = SETTING_LIVE },
    { "blow_dim",        SETTING_BOOL,  offsetof(Settings, blow_dim),        "1",
      .label = "3D: hard blow darkens", .menu = SETTING_LIVE },
    { "blow_slow",       SETTING_BOOL,  offsetof(Settings, blow_slow),       "1",
      .label = "3D: hard blow slows time", .menu = SETTING_LIVE },
    { "sound",           SETTING_BOOL,  offsetof(Settings, sound),           "1",
      .label = "sound", .menu = SETTING_LIVE },
    { "volume",          SETTING_INT,   offsetof(Settings, volume_pct),      "70",
      .label = "volume, %", .min = 0, .max = 100, .menu = SETTING_LIVE, .menu_step = 10 },
    { "combat",          SETTING_BOOL,  offsetof(Settings, combat),          "0",
      .label = "enemies", .menu = SETTING_LOCKED },
    { "pad_deadzone",    SETTING_FLOAT, offsetof(Settings, input.stick_deadzone), "0.24",
      .label = "part of the gamepad stick's travel that reads as centred", .min = 0, .max = 0.9 },
    { "detail",          SETTING_ENUM,  offsetof(Settings, detail),          "auto",
      .label = "work for the graphics card in the 3D view", .words = "auto|full|light" },
    { "camera_near",     SETTING_INT,   offsetof(Settings, camera_breath.near_pct), "25",
      .label = "3D: nearer with sword or at rest, %", .min = 0, .max = 50,
      .menu = SETTING_LIVE, .menu_step = 5 },
    { "camera_far",      SETTING_INT,   offsetof(Settings, camera_breath.far_pct), "15",
      .label = "3D: farther when running, %", .min = 0, .max = 40,
      .menu = SETTING_LIVE, .menu_step = 5 },
    { "blow_kick",       SETTING_BOOL,  offsetof(Settings, camera_breath.kicks), "1",
      .label = "3D: hard blow pushes the camera", .menu = SETTING_LIVE },
};
/* clang-format on */
enum { ROW_COUNT = sizeof ROWS / sizeof ROWS[0] };
typedef char rows_fit_setting_rows[ROW_COUNT <= SETTINGS_ROWS_MAX ? 1 : -1];

static const char FILE_HEADER[] =
    "# ascii-samurai settings: key=value, one per line; a line that starts with '#' is a\n"
    "# comment. A missing key keeps its default. A bad value is reported at start-up and its\n"
    "# default is used; the game still starts.\n"
    "# Keys: key_<action>=<key>[,<key>...] replaces that action's keys, none unbinds it. The\n"
    "# names are in the README. For example, without the '#':\n"
    "#key_jump=space,pad_a\n";
static const char BYTE_ORDER_MARK[] = "\xEF\xBB\xBF";

typedef struct { /* a file read whole */
    char *bytes; /* owned; NULL when there is no file or it cannot be read */
    size_t len;
    const char *error; /* why it cannot be read; NULL when it was read or does not exist */
} FileBytes;

typedef struct {
    Settings *settings;
    const char *name;
    FILE *out;
    int32_t set_on_line[ROW_COUNT];      /* per row: the line that last set it, 0 = none yet */
    int32_t keys_set_on_line[ACT_COUNT]; /* the same for the key_<action> lines */
    int32_t line_no;
    int32_t warnings;
} Parse;

static int32_t warn_not_read(const char *path, const char *reason, FILE *warnings);
static bool warn_not_saved(const char *path, const char *reason, FILE *warnings);
static FileBytes read_file(const char *path);
static Settings defaults_but(const Settings *s, const SettingRows *changed);
static bool write_updated(const Settings *s, const SettingRows *changed, TextSpan old, FILE *out);
static void write_line(const SettingRow *row, const Settings *s, FILE *out);
static void write_row(const SettingRow *row, const Settings *s, FILE *out);

static TextSpan without_byte_order_mark(TextSpan text);
static void parse_line(Parse *parse, TextSpan line);
static bool split_line(TextSpan line, TextSpan *out_key, TextSpan *out_value);
static const SettingRow *row_of(TextSpan key);
static bool parse_key_line(Parse *parse, TextSpan key, TextSpan value);
static void warn_if_set_before(Parse *parse, const char *key, int32_t *set_on_line);
static void apply_value(Parse *parse, const SettingRow *row, TextSpan value);
static void warn(Parse *parse, const char *format, ...) __attribute__((format(printf, 2, 3)));

static void store_fallback(const SettingRow *row, void *field);
static bool store_value(const SettingRow *row, TextSpan value, void *field);

void settings_defaults(Settings *s) {
    assert(s);
    input_config_defaults(&s->input);
    for (int32_t i = 0; i < ROW_COUNT; i++) {
        store_fallback(&ROWS[i], (char *)s + ROWS[i].offset);
    }
}

int32_t settings_parse(Settings *s, SettingsText text, FILE *warnings) {
    assert(s);
    Parse parse = { .settings = s, .name = text.name, .out = warnings };
    TextSpan rest = without_byte_order_mark((TextSpan){ text.bytes, text.len });
    while (rest.len > 0) {
        parse.line_no++;
        parse_line(&parse, text_span_trimmed(text_span_take_line(&rest)));
    }
    if (warnings && parse.warnings > WARNINGS_SHOWN_MAX) {
        fprintf(warnings, "%s: %d more problems like these\n", text.name ? text.name : "settings",
                parse.warnings - WARNINGS_SHOWN_MAX);
    }
    return parse.warnings;
}

int32_t settings_load(Settings *s, const char *path, FILE *warnings) {
    FileBytes file = read_file(path);
    if (file.error) {
        return warn_not_read(path, file.error, warnings);
    }
    if (!file.bytes) {
        return 0;
    }
    int32_t count = settings_parse(s, (SettingsText){ file.bytes, file.len, path }, warnings);
    free(file.bytes);
    return count;
}

bool settings_parse_line(Settings *s, const char *line) {
    return settings_parse(s, (SettingsText){ line, strlen(line), NULL }, stderr) == 0;
}

bool settings_write(const Settings *s, FILE *out) {
    assert(s && out);
    fputs(FILE_HEADER, out);
    for (int32_t i = 0; i < ROW_COUNT; i++) {
        write_row(&ROWS[i], s, out);
    }
    return fflush(out) == 0 && !ferror(out);
}

bool settings_save(const Settings *s, const SettingRows *changed, const char *path,
                   FILE *warnings) {
    assert(s && changed);
    FileBytes old = read_file(path);
    if (old.error) { /* replacing it would lose the lines that cannot be seen */
        return warn_not_saved(path, old.error, warnings);
    }
    ReplaceFile file;
    const char *error = replace_file_begin(&file, path);
    if (!error) {
        Settings fresh = defaults_but(s, changed);
        bool written = old.bytes
                           ? write_updated(s, changed, (TextSpan){ old.bytes, old.len }, file.out)
                           : settings_write(&fresh, file.out);
        error = replace_file_end(&file, written);
    }
    free(old.bytes);
    return error ? warn_not_saved(path, error, warnings) : true;
}

int32_t settings_row_count(void) {
    return ROW_COUNT;
}

SettingView settings_view(const Settings *s, int32_t row_index) {
    assert(s && row_index >= 0 && row_index < ROW_COUNT);
    const SettingRow *row = &ROWS[row_index];
    const void *field = (const char *)s + row->offset;
    SettingView view = { row->key, row->label, row->menu, "" };
    if (row->kind == SETTING_BOOL) {
        strcpy(view.value, *(const unsigned char *)field ? "on" : "off");
    } else if (row->menu_words) {
        setting_value_format_words(row->menu_words, field, view.value);
    } else if (field == &s->cells_per_metre) { /* a player thinks in how much he sees */
        float metres = (float)(s->fb_w / s->cell_w) / s->cells_per_metre;
        snprintf(view.value, sizeof view.value, "%g m across", round((double)metres * 10.0) / 10.0);
    } else if (field == &s->look_ahead_pct) {
        snprintf(view.value, sizeof view.value, "%d %%", s->look_ahead_pct);
    } else {
        setting_value_format(row, field, view.value);
    }
    return view;
}

bool settings_step(Settings *s, int32_t row_index, int32_t direction) {
    assert(s && row_index >= 0 && row_index < ROW_COUNT);
    const SettingRow *row = &ROWS[row_index];
    void *field = (char *)s + row->offset;
    char before[SETTING_VALUE_CHARS], after[SETTING_VALUE_CHARS];
    if (row->menu == SETTING_LOCKED || row->menu == SETTING_FILE_ONLY) {
        return false;
    }
    setting_value_format(row, field, before);
    setting_value_step(row, field, direction, after);
    return strcmp(before, after) != 0 &&
           store_value(row, (TextSpan){ after, strlen(after) }, field);
}

static int32_t warn_not_read(const char *path, const char *reason, FILE *warnings) {
    if (warnings) {
        fprintf(warnings, "%s: %s; no setting was read from it\n", path, reason);
    }
    return 1;
}

static bool warn_not_saved(const char *path, const char *reason, FILE *warnings) {
    if (warnings) {
        fprintf(warnings, "%s: cannot save the settings (%s)\n", path, reason);
    }
    return false;
}

static FileBytes read_file(const char *path) {
    FileBytes read = { 0 };
    FILE *file = fopen(path, "rb");
    if (!file) {
        read.error = errno == ENOENT ? NULL : strerror(errno);
        return read;
    }
    read.bytes = malloc(FILE_MAX_BYTES + 1);
    if (!read.bytes) {
        read.error = "out of memory";
    } else {
        read.len = fread(read.bytes, 1, FILE_MAX_BYTES + 1, file);
        read.error = ferror(file)                ? "read error"
                     : read.len > FILE_MAX_BYTES ? "larger than 1 MiB"
                                                 : NULL;
    }
    fclose(file);
    if (read.error) {
        free(read.bytes);
        read.bytes = NULL;
    }
    return read;
}

static Settings defaults_but(const Settings *s, const SettingRows *changed) {
    Settings mixed;
    settings_defaults(&mixed);
    for (int32_t i = 0; i < ROW_COUNT; i++) {
        if (changed->has[i]) {
            char value[SETTING_VALUE_CHARS];
            setting_value_format(&ROWS[i], (const char *)s + ROWS[i].offset, value);
            if (!store_value(&ROWS[i], (TextSpan){ value, strlen(value) },
                             (char *)&mixed + ROWS[i].offset)) {
                assert(!"settings: a stored value is not one its row allows");
            }
        }
    }
    return mixed;
}

/* The old text with the values of the changed rows in it. */
static bool write_updated(const Settings *s, const SettingRows *changed, TextSpan old, FILE *out) {
    bool in_file[ROW_COUNT] = { false };
    TextSpan rest = without_byte_order_mark(old);
    fwrite(old.at, 1, old.len - rest.len, out);
    while (rest.len > 0) {
        TextSpan line = text_span_take_line(&rest), key, value;
        const SettingRow *row = split_line(line, &key, &value) ? row_of(key) : NULL;
        if (!row || !changed->has[row - ROWS]) {
            fwrite(line.at, 1, (size_t)(rest.at - line.at), out); /* with its line ending */
        } else if (!in_file[row - ROWS]) {
            write_line(row, s, out);
            fputs(line.at[line.len - 1] == '\r' ? "\r\n" : "\n", out);
            in_file[row - ROWS] = true;
        }
    }
    for (int32_t i = 0; i < ROW_COUNT; i++) {
        if (changed->has[i] && !in_file[i]) {
            write_row(&ROWS[i], s, out);
        }
    }
    return fflush(out) == 0 && !ferror(out);
}

static void write_line(const SettingRow *row, const Settings *s, FILE *out) {
    char value[SETTING_VALUE_CHARS];
    setting_value_format(row, (const char *)s + row->offset, value);
    fprintf(out, "%s=%s", row->key, value);
}

static void write_row(const SettingRow *row, const Settings *s, FILE *out) {
    char allowed[SETTING_ALLOWED_CHARS];
    setting_value_describe(row, allowed);
    fprintf(out, "\n# %s (%s; default %s)\n", row->label, allowed, row->fallback);
    write_line(row, s, out);
    fputc('\n', out);
}

static TextSpan without_byte_order_mark(TextSpan text) {
    size_t mark_len = sizeof BYTE_ORDER_MARK - 1;
    if (text.len >= mark_len && memcmp(text.at, BYTE_ORDER_MARK, mark_len) == 0) {
        return (TextSpan){ text.at + mark_len, text.len - mark_len };
    }
    return text;
}

static void parse_line(Parse *parse, TextSpan line) {
    char shown[TEXT_QUOTE_CHARS];
    if (line.len == 0 || line.at[0] == COMMENT_CHAR) {
        return;
    }
    TextSpan key, value;
    if (!split_line(line, &key, &value)) {
        warn(parse, "expected key=value, got \"%s\"; line ignored", text_span_quote(line, shown));
        return;
    }
    const SettingRow *row = row_of(key);
    if (!row && parse_key_line(parse, key, value)) {
        return;
    }
    if (!row) {
        warn(parse, "unknown key \"%s\"; line ignored", text_span_quote(key, shown));
        return;
    }
    warn_if_set_before(parse, row->key, &parse->set_on_line[row - ROWS]);
    apply_value(parse, row, value);
}

/* "key = value" into its two trimmed halves; false when there is no '='. */
static bool split_line(TextSpan line, TextSpan *out_key, TextSpan *out_value) {
    const char *equals = memchr(line.at, '=', line.len);
    if (!equals) {
        return false;
    }
    size_t key_len = (size_t)(equals - line.at);
    *out_key = text_span_trimmed((TextSpan){ line.at, key_len });
    *out_value = text_span_trimmed((TextSpan){ equals + 1, line.len - key_len - 1 });
    return true;
}

static const SettingRow *row_of(TextSpan key) {
    for (int32_t i = 0; i < ROW_COUNT; i++) {
        if (strlen(ROWS[i].key) == key.len && memcmp(ROWS[i].key, key.at, key.len) == 0) {
            return &ROWS[i];
        }
    }
    return NULL;
}

/* A key_<action> line goes to input.c; false when the key is not one. */
static bool parse_key_line(Parse *parse, TextSpan key, TextSpan value) {
    char setting[KEY_SETTING_CHARS], keys[KEY_LIST_CHARS], shown[TEXT_QUOTE_CHARS];
    if (!text_span_copy(key, setting, sizeof setting)) {
        return false;
    }
    Action action = input_config_action(setting);
    if (action == ACT_COUNT) {
        return false;
    }
    if (!text_span_copy(value, keys, sizeof keys)) {
        keys[0] = 0; /* no list either: input.c puts the default keys back */
    }
    warn_if_set_before(parse, setting, &parse->keys_set_on_line[action]);
    if (!input_config_parse(&parse->settings->input, setting, keys)) {
        warn(parse, "%s: \"%s\" is not a list of key names; using the default keys", setting,
             text_span_quote(value, shown));
    }
    return true;
}

static void warn_if_set_before(Parse *parse, const char *key, int32_t *set_on_line) {
    if (*set_on_line) {
        warn(parse, "%s: already set on line %d; this line wins", key, *set_on_line);
    }
    *set_on_line = parse->line_no;
}

static void apply_value(Parse *parse, const SettingRow *row, TextSpan value) {
    void *field = (char *)parse->settings + row->offset;
    if (store_value(row, value, field)) {
        return;
    }
    char shown[TEXT_QUOTE_CHARS], allowed[SETTING_ALLOWED_CHARS];
    store_fallback(row, field);
    setting_value_describe(row, allowed);
    warn(parse, "%s: \"%s\" is not %s; using the default %s", row->key,
         text_span_quote(value, shown), allowed, row->fallback);
}

static void warn(Parse *parse, const char *format, ...) {
    parse->warnings++;
    if (!parse->out || parse->warnings > WARNINGS_SHOWN_MAX) {
        return;
    }
    if (parse->name) {
        fprintf(parse->out, "%s:%d: ", parse->name, parse->line_no);
    }
    va_list args;
    va_start(args, format);
    vfprintf(parse->out, format, args);
    va_end(args);
    fputc('\n', parse->out);
}

static void store_fallback(const SettingRow *row, void *field) {
    TextSpan fallback = { row->fallback, strlen(row->fallback) };
    if (!store_value(row, fallback, field)) {
        assert(!"settings: a row's default is not a value the row allows");
    }
}

/* The one way a field is written: defaults go through the same checks as the file. */
static bool store_value(const SettingRow *row, TextSpan value, void *field) {
    char text[SETTING_VALUE_CHARS];
    return text_span_copy(value, text, sizeof text) && setting_value_parse(row, text, field);
}
