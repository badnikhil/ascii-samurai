#include "settings.h"

#include <assert.h>
#include <errno.h>
#include <float.h>
#include <math.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "replace_file.h"

#define COMMENT_CHAR '#'
#define WORD_SEPARATOR "|"
#define VALUE_CHARS SETTING_VALUE_CHARS /* longer text is no value of any row */
#define QUOTE_SHOWN_CHARS 40            /* of the offending text, in a warning */
#define QUOTE_CUT_MARK "..."
#define QUOTE_CHARS (QUOTE_SHOWN_CHARS + sizeof QUOTE_CUT_MARK)
#define ALLOWED_CHARS 96          /* "a whole number from A to B", "one of a|b|c" */
#define FLOAT_ROUND_TRIP_DIGITS 9 /* always enough to read a float back exactly */
#define FILE_MAX_BYTES (1 << 20)  /* far above any settings file; a bigger one is not read */
#define WARNINGS_SHOWN_MAX 20     /* a junk file has one problem per line */
#define KEY_SETTING_CHARS 32      /* "key_<action>" */
#define KEY_LIST_CHARS 1024       /* room for the name of every key there is */
#define CELL_PX_STEP 2            /* view.h FINE_SCALE: the figure grid halves each cell */

/* A kind fixes the C type of the row's field. */
typedef enum {
    SETTING_BOOL,  /* bool */
    SETTING_INT,   /* int32_t, or uint32_t for a range that starts at 0 or above */
    SETTING_FLOAT, /* float */
    SETTING_ENUM   /* an int-sized enum that counts from 0 */
} SettingKind;

/* A row gives the first four fields in order and names the rest: every row its
 * label, a kind its own limits. */
typedef struct {
    const char *key;
    SettingKind kind;
    size_t offset;          /* of the field inside Settings */
    const char *fallback;   /* the default, written as it would be in the file */
    const char *label;      /* its name in the menu and in the saved file's comment */
    double min, max;        /* INT, FLOAT: inclusive; INT stays inside int32_t */
    int32_t step;           /* INT: the value is a multiple of it; 0 = any */
    const char *words;      /* ENUM: "first|second", the value is the word's position */
    const char *menu_words; /* ENUM: the same in the menu's words; left out = `words` */
    SettingMenu menu;       /* left out = SETTING_FILE_ONLY */
    double menu_step;       /* INT, FLOAT: what one press left or right moves the value by */
} SettingRow;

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
    { "seed",            SETTING_INT,   offsetof(Settings, seed),            "7",
      .label = "world seed", .min = 0, .max = INT32_MAX,
      .menu = SETTING_RESTART, .menu_step = 1 },
    { "rain",            SETTING_INT,   offsetof(Settings, rain_pct),        "100",
      .label = "how often it rains, % of Kyoto", .min = 0, .max = 200,
      .menu = SETTING_LIVE, .menu_step = 25 },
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
static const char TRUE_WORDS[] = "1|true|yes|on";
static const char FALSE_WORDS[] = "0|false|no|off";

typedef struct {
    const char *at;
    size_t len;
} Span;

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
static bool write_updated(const Settings *s, const SettingRows *changed, Span old, FILE *out);
static void write_line(const SettingRow *row, const Settings *s, FILE *out);
static void write_row(const SettingRow *row, const Settings *s, FILE *out);

static Span without_byte_order_mark(Span text);
static Span take_line(Span *rest);
static void parse_line(Parse *parse, Span line);
static bool split_line(Span line, Span *out_key, Span *out_value);
static Span trimmed(Span span);
static bool is_space(char ch);
static const SettingRow *row_of(Span key);
static bool parse_key_line(Parse *parse, Span key, Span value);
static void warn_if_set_before(Parse *parse, const char *key, int32_t *set_on_line);
static void apply_value(Parse *parse, const SettingRow *row, Span value);
static void warn(Parse *parse, const char *format, ...) __attribute__((format(printf, 2, 3)));
static const char *quote(Span span, char *out);
static bool is_printable(char ch);

static void store_fallback(const SettingRow *row, void *field);
static bool store_value(const SettingRow *row, Span value, void *field);
static bool copy_text(Span span, char *out, size_t size);
static bool parse_value(const SettingRow *row, const char *text, void *field);
static void format_value(const SettingRow *row, const void *field, char *out);
static void describe_allowed(const SettingRow *row, char *out);
static bool parse_bool(const char *text, void *field);
static bool parse_int(const SettingRow *row, const char *text, void *field);
static bool parse_float(const SettingRow *row, const char *text, void *field);
static bool parse_enum(const char *words, const char *text, void *field);
static int32_t word_position(const char *words, const char *text);
static void format_int(const void *field, char *out);
static void format_float(const void *field, char *out);
static void format_enum(const char *words, const void *field, char *out);
static const char *word_at(const char *words, int32_t position);
static void step_value(const SettingRow *row, const void *field, int32_t direction, char *out);
static double stepped_number(const SettingRow *row, double value, int32_t direction);
static int32_t word_count(const char *words);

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
    Span rest = without_byte_order_mark((Span){ text.bytes, text.len });
    while (rest.len > 0) {
        parse.line_no++;
        parse_line(&parse, trimmed(take_line(&rest)));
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
        bool written = old.bytes ? write_updated(s, changed, (Span){ old.bytes, old.len }, file.out)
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
        format_enum(row->menu_words, field, view.value);
    } else if (field == &s->cells_per_metre) { /* a player thinks in how much he sees */
        float metres = (float)(s->fb_w / s->cell_w) / s->cells_per_metre;
        snprintf(view.value, sizeof view.value, "%g m across", round((double)metres * 10.0) / 10.0);
    } else if (field == &s->look_ahead_pct) {
        snprintf(view.value, sizeof view.value, "%d %%", s->look_ahead_pct);
    } else {
        format_value(row, field, view.value);
    }
    return view;
}

bool settings_step(Settings *s, int32_t row_index, int32_t direction) {
    assert(s && row_index >= 0 && row_index < ROW_COUNT);
    const SettingRow *row = &ROWS[row_index];
    void *field = (char *)s + row->offset;
    char before[VALUE_CHARS], after[VALUE_CHARS];
    if (row->menu == SETTING_LOCKED || row->menu == SETTING_FILE_ONLY) {
        return false;
    }
    format_value(row, field, before);
    step_value(row, field, direction, after);
    return strcmp(before, after) != 0 && store_value(row, (Span){ after, strlen(after) }, field);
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
            char value[VALUE_CHARS];
            format_value(&ROWS[i], (const char *)s + ROWS[i].offset, value);
            if (!store_value(&ROWS[i], (Span){ value, strlen(value) },
                             (char *)&mixed + ROWS[i].offset)) {
                assert(!"settings: a stored value is not one its row allows");
            }
        }
    }
    return mixed;
}

/* The old text with the values of the changed rows in it. */
static bool write_updated(const Settings *s, const SettingRows *changed, Span old, FILE *out) {
    bool in_file[ROW_COUNT] = { false };
    Span rest = without_byte_order_mark(old);
    fwrite(old.at, 1, old.len - rest.len, out);
    while (rest.len > 0) {
        Span line = take_line(&rest), key, value;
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
    char value[VALUE_CHARS];
    format_value(row, (const char *)s + row->offset, value);
    fprintf(out, "%s=%s", row->key, value);
}

static void write_row(const SettingRow *row, const Settings *s, FILE *out) {
    char allowed[ALLOWED_CHARS];
    describe_allowed(row, allowed);
    fprintf(out, "\n# %s (%s; default %s)\n", row->label, allowed, row->fallback);
    write_line(row, s, out);
    fputc('\n', out);
}

static Span without_byte_order_mark(Span text) {
    size_t mark_len = sizeof BYTE_ORDER_MARK - 1;
    if (text.len >= mark_len && memcmp(text.at, BYTE_ORDER_MARK, mark_len) == 0) {
        return (Span){ text.at + mark_len, text.len - mark_len };
    }
    return text;
}

/* The line without its '\n'; a "\r\n" ending loses its '\r' when the line is trimmed. */
static Span take_line(Span *rest) {
    const char *newline = memchr(rest->at, '\n', rest->len);
    size_t line_len = newline ? (size_t)(newline - rest->at) : rest->len;
    size_t taken = newline ? line_len + 1 : line_len;
    Span line = { rest->at, line_len };
    *rest = (Span){ rest->at + taken, rest->len - taken };
    return line;
}

static void parse_line(Parse *parse, Span line) {
    char shown[QUOTE_CHARS];
    if (line.len == 0 || line.at[0] == COMMENT_CHAR) {
        return;
    }
    Span key, value;
    if (!split_line(line, &key, &value)) {
        warn(parse, "expected key=value, got \"%s\"; line ignored", quote(line, shown));
        return;
    }
    const SettingRow *row = row_of(key);
    if (!row && parse_key_line(parse, key, value)) {
        return;
    }
    if (!row) {
        warn(parse, "unknown key \"%s\"; line ignored", quote(key, shown));
        return;
    }
    warn_if_set_before(parse, row->key, &parse->set_on_line[row - ROWS]);
    apply_value(parse, row, value);
}

/* "key = value" into its two trimmed halves; false when there is no '='. */
static bool split_line(Span line, Span *out_key, Span *out_value) {
    const char *equals = memchr(line.at, '=', line.len);
    if (!equals) {
        return false;
    }
    size_t key_len = (size_t)(equals - line.at);
    *out_key = trimmed((Span){ line.at, key_len });
    *out_value = trimmed((Span){ equals + 1, line.len - key_len - 1 });
    return true;
}

static Span trimmed(Span span) {
    while (span.len > 0 && is_space(span.at[0])) {
        span.at++;
        span.len--;
    }
    while (span.len > 0 && is_space(span.at[span.len - 1])) {
        span.len--;
    }
    return span;
}

static bool is_space(char ch) {
    return ch == ' ' || (ch >= '\t' && ch <= '\r'); /* tab, LF, VT, FF, CR */
}

static const SettingRow *row_of(Span key) {
    for (int32_t i = 0; i < ROW_COUNT; i++) {
        if (strlen(ROWS[i].key) == key.len && memcmp(ROWS[i].key, key.at, key.len) == 0) {
            return &ROWS[i];
        }
    }
    return NULL;
}

/* A key_<action> line goes to input.c; false when the key is not one. */
static bool parse_key_line(Parse *parse, Span key, Span value) {
    char setting[KEY_SETTING_CHARS], keys[KEY_LIST_CHARS], shown[QUOTE_CHARS];
    if (!copy_text(key, setting, sizeof setting)) {
        return false;
    }
    Action action = input_config_action(setting);
    if (action == ACT_COUNT) {
        return false;
    }
    if (!copy_text(value, keys, sizeof keys)) {
        keys[0] = 0; /* no list either: input.c puts the default keys back */
    }
    warn_if_set_before(parse, setting, &parse->keys_set_on_line[action]);
    if (!input_config_parse(&parse->settings->input, setting, keys)) {
        warn(parse, "%s: \"%s\" is not a list of key names; using the default keys", setting,
             quote(value, shown));
    }
    return true;
}

static void warn_if_set_before(Parse *parse, const char *key, int32_t *set_on_line) {
    if (*set_on_line) {
        warn(parse, "%s: already set on line %d; this line wins", key, *set_on_line);
    }
    *set_on_line = parse->line_no;
}

static void apply_value(Parse *parse, const SettingRow *row, Span value) {
    void *field = (char *)parse->settings + row->offset;
    if (store_value(row, value, field)) {
        return;
    }
    char shown[QUOTE_CHARS], allowed[ALLOWED_CHARS];
    store_fallback(row, field);
    describe_allowed(row, allowed);
    warn(parse, "%s: \"%s\" is not %s; using the default %s", row->key, quote(value, shown),
         allowed, row->fallback);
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

/* Bounded and printable, so a warning stays one readable line whatever the file holds. */
static const char *quote(Span span, char *out) {
    size_t shown = span.len < QUOTE_SHOWN_CHARS ? span.len : QUOTE_SHOWN_CHARS;
    for (size_t i = 0; i < shown; i++) {
        out[i] = is_printable(span.at[i]) ? span.at[i] : '?';
    }
    strcpy(out + shown, span.len > shown ? QUOTE_CUT_MARK : "");
    return out;
}

static bool is_printable(char ch) {
    return ch >= ' ' && ch <= '~';
}

static void store_fallback(const SettingRow *row, void *field) {
    Span fallback = { row->fallback, strlen(row->fallback) };
    if (!store_value(row, fallback, field)) {
        assert(!"settings: a row's default is not a value the row allows");
    }
}

/* The one way a field is written: defaults go through the same checks as the file. */
static bool store_value(const SettingRow *row, Span value, void *field) {
    char text[VALUE_CHARS];
    return copy_text(value, text, sizeof text) && parse_value(row, text, field);
}

/* False when the text does not fit or holds a byte that is not printable: never cut. */
static bool copy_text(Span span, char *out, size_t size) {
    if (span.len >= size) {
        return false;
    }
    for (size_t i = 0; i < span.len; i++) {
        if (!is_printable(span.at[i])) {
            return false;
        }
    }
    memcpy(out, span.at, span.len);
    out[span.len] = 0;
    return true;
}

/* parse_value, format_value, describe_allowed and step_value are the four places that
 * know every kind; no default case, so -Wswitch names a kind that one of them misses. */
static bool parse_value(const SettingRow *row, const char *text, void *field) {
    switch (row->kind) {
    case SETTING_BOOL: return parse_bool(text, field);
    case SETTING_INT: return parse_int(row, text, field);
    case SETTING_FLOAT: return parse_float(row, text, field);
    case SETTING_ENUM: return parse_enum(row->words, text, field);
    }
    return false;
}

static void format_value(const SettingRow *row, const void *field, char *out) {
    switch (row->kind) {
    case SETTING_BOOL: strcpy(out, *(const unsigned char *)field ? "1" : "0"); break;
    case SETTING_INT: format_int(field, out); break;
    case SETTING_FLOAT: format_float(field, out); break;
    case SETTING_ENUM: format_enum(row->words, field, out); break;
    }
}

static void describe_allowed(const SettingRow *row, char *out) {
    switch (row->kind) {
    case SETTING_BOOL:
        snprintf(out, ALLOWED_CHARS, "1 or 0 (also true/false, yes/no, on/off)");
        break;
    case SETTING_INT:
        if (row->step > 1) {
            snprintf(out, ALLOWED_CHARS, "a multiple of %d from %.0f to %.0f", row->step, row->min,
                     row->max);
        } else {
            snprintf(out, ALLOWED_CHARS, "a whole number from %.0f to %.0f", row->min, row->max);
        }
        break;
    case SETTING_FLOAT:
        snprintf(out, ALLOWED_CHARS, "a number from %g to %g", row->min, row->max);
        break;
    case SETTING_ENUM: snprintf(out, ALLOWED_CHARS, "one of %s", row->words); break;
    }
}

static bool parse_bool(const char *text, void *field) {
    bool on = word_position(TRUE_WORDS, text) >= 0;
    if (!on && word_position(FALSE_WORDS, text) < 0) {
        return false;
    }
    memcpy(field, &on, sizeof on);
    return true;
}

/* strtoll saturates on overflow, and a saturated value is outside every row's range. */
static bool parse_int(const SettingRow *row, const char *text, void *field) {
    char *end;
    long long value = strtoll(text, &end, 10);
    bool is_whole_number = end != text && *end == 0;
    bool in_range = (double)value >= row->min && (double)value <= row->max;
    bool on_step = row->step <= 1 || value % row->step == 0;
    if (!is_whole_number || !in_range || !on_step) {
        return false;
    }
    int32_t stored = (int32_t)value;
    memcpy(field, &stored, sizeof stored);
    return true;
}

static bool parse_float(const SettingRow *row, const char *text, void *field) {
    char *end;
    double value = strtod(text, &end);
    bool is_hex = strpbrk(text, "xX") != NULL; /* strtod takes it; the whole numbers do not */
    bool is_number = end != text && *end == 0 && isfinite(value) && !is_hex;
    if (!is_number || value < row->min || value > row->max) {
        return false;
    }
    float stored = (float)value;
    memcpy(field, &stored, sizeof stored);
    return true;
}

static bool parse_enum(const char *words, const char *text, void *field) {
    int32_t position = word_position(words, text);
    if (position < 0) {
        return false;
    }
    memcpy(field, &position, sizeof position);
    return true;
}

/* Where `text` stands in "first|second|third" (letter case ignored), or -1. */
static int32_t word_position(const char *words, const char *text) {
    size_t text_len = strlen(text);
    int32_t position = 0;
    for (const char *word = words;; position++) {
        size_t word_len = strcspn(word, WORD_SEPARATOR);
        if (word_len == text_len && strncasecmp(word, text, word_len) == 0) {
            return position;
        }
        if (!word[word_len]) {
            return -1;
        }
        word += word_len + 1;
    }
}

static void format_int(const void *field, char *out) {
    int32_t stored;
    memcpy(&stored, field, sizeof stored);
    snprintf(out, VALUE_CHARS, "%d", stored);
}

/* The shortest text that reads back as the same float: 0.1, not 0.100000001. */
static void format_float(const void *field, char *out) {
    float value;
    memcpy(&value, field, sizeof value);
    snprintf(out, VALUE_CHARS, "%.*g", FLT_DIG, (double)value);
    if (strtof(out, NULL) != value) {
        snprintf(out, VALUE_CHARS, "%.*g", FLOAT_ROUND_TRIP_DIGITS, (double)value);
    }
}

/* A position past the last word is written as its number, which the parser rejects. */
static void format_enum(const char *words, const void *field, char *out) {
    int32_t position;
    memcpy(&position, field, sizeof position);
    const char *word = position >= 0 ? word_at(words, position) : NULL;
    if (word) {
        snprintf(out, VALUE_CHARS, "%.*s", (int)strcspn(word, WORD_SEPARATOR), word);
    } else {
        snprintf(out, VALUE_CHARS, "%d", position);
    }
}

/* The word at `position` of "first|second|third", or NULL past the last one. */
static const char *word_at(const char *words, int32_t position) {
    const char *word = words;
    for (int32_t i = 0; i < position; i++) {
        word += strcspn(word, WORD_SEPARATOR);
        if (!*word) {
            return NULL;
        }
        word++;
    }
    return word;
}

/* The row's value one press to the left or right, as text for store_value to check. */
static void step_value(const SettingRow *row, const void *field, int32_t direction, char *out) {
    int32_t whole;
    float number;
    switch (row->kind) {
    case SETTING_BOOL: strcpy(out, *(const unsigned char *)field ? "0" : "1"); break;
    case SETTING_INT:
        memcpy(&whole, field, sizeof whole);
        snprintf(out, VALUE_CHARS, "%.0f", stepped_number(row, whole, direction));
        break;
    case SETTING_FLOAT:
        memcpy(&number, field, sizeof number);
        number = (float)stepped_number(row, (double)number, direction);
        format_float(&number, out);
        break;
    case SETTING_ENUM:
        memcpy(&whole, field, sizeof whole);
        whole =
            (whole + (direction < 0 ? -1 : 1) + word_count(row->words)) % word_count(row->words);
        format_enum(row->words, &whole, out);
        break;
    }
}

/* The next multiple of the row's menu step on that side of `value`, kept inside the range. From
 * outside it (Z zooms past both ends) a press never moves the other way. */
static double stepped_number(const SettingRow *row, double value, int32_t direction) {
    double step = row->menu_step;
    if (step <= 0) {
        return value;
    }
    double next =
        direction < 0 ? ceil(value / step) * step - step : floor(value / step) * step + step;
    double kept = fmin(fmax(next, row->min), row->max);
    return (kept > value) == (direction > 0) ? kept : value;
}

static int32_t word_count(const char *words) {
    int32_t count = 1;
    for (const char *ch = words; *ch; ch++) {
        count += *ch == WORD_SEPARATOR[0];
    }
    return count;
}
