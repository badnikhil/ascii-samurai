/* settings: the written file, saving, loading and a fuzz of the parser. Files
 * are written under build/ by these tests; the owner's settings.cfg is never
 * opened. */
#include "check.h"

#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "rng.h"
#include "settings.h"
#include "settings_fixture.h"

#define TEMP(name) test_tmp_path(name ".tmp") /* what settings_save writes first */
#define DIRECTORY_NOT_FILE "build"
#define FULL_DISK "/dev/full" /* every write to it fails with "no space left" */
#define FILE_TEXT_CHARS 1024
#define LINE_CHARS 512
#define LONG_COMMENT_CHARS 5000
#define TOO_LARGE_BYTES ((1 << 20) + 1) /* one byte over what settings_load reads */
#define FUZZ_SEED 2026
#define FUZZ_ROUNDS 4000
#define FUZZ_LINES_MAX 4
#define FUZZ_KEYS_MAX 64
#define FUZZ_VALUE_CHARS 12
#define FUZZ_LINE_CHARS 96
#define FUZZ_TEXT_CHARS (FUZZ_LINES_MAX * FUZZ_LINE_CHARS)

static const char EVERY_KEY_CHANGED[] = "fb_width=1280\nfb_height=720\ncell_width=12\n"
                                        "cell_height=24\ncells_per_metre=12.7\nfullscreen=off\n"
                                        "view=side\nseed=2026\ncombat=on\n";
static const char *const FUZZ_VALUES[] = {
    "nan",  "inf", "-0",  "1e999", "true", "OFF",     "side",
    "",     "7",   "2.5", "-8",    "0x10", "#",       "=",
    "1280", "720", "12",  "24",    "16",   "TOPDOWN", "9999999999999999999999"
};

typedef struct { /* the keys of a written settings file, pointing into its text */
    const char *at[FUZZ_KEYS_MAX];
    size_t len[FUZZ_KEYS_MAX];
    uint32_t count;
} Keys;

static bool write_bytes(const char *path, const char *bytes, size_t len);
static bool file_exists(const char *path);
static bool file_holds(const char *path, const char *text);
static bool holds_allowed_values(const Settings *s);
static Keys keys_of(const char *written);
static size_t fuzz_text(Rng *rng, const Keys *keys, char *out);
static size_t fuzz_line(Rng *rng, const Keys *keys, char *out);

TEST(written_file_reads_back_to_the_same_settings) {
    Settings s = default_settings(), read_back = default_settings();
    Capture written;
    CHECK(apply(&s, EVERY_KEY_CHANGED) == 0 && s.fb_w == 1280 && s.combat); /* fixture */
    CHECK(write_settings(&s, &written));                                    /* write */
    CHECK(apply(&read_back, written.text) == 0); /* the written file parses without a warning */
    /* sizes and scale */
    CHECK(read_back.fb_w == 1280 && read_back.fb_h == 720 && read_back.cell_w == 12 &&
          read_back.cell_h == 24 && read_back.cells_per_metre == 12.7f);
    /* switches, view and seed */
    CHECK(!read_back.fullscreen && read_back.view == VIEW_SIDE && read_back.seed == 2026 &&
          read_back.combat);
}

TEST(written_file_carries_label_range_and_default) {
    Settings s = default_settings();
    Capture written;
    /* starts with a comment header */
    CHECK(write_settings(&s, &written) && written.text[0] == '#');
    /* an int row: label, range, default, then key=value */
    CHECK(strstr(written.text, "\n# screen width, pixels (a whole number from 320 to 7680; "
                               "default 1920)\nfb_width=1920\n"));
    /* the view row lists its words */
    CHECK(strstr(written.text, "(one of topdown|side|world; default topdown)\nview=topdown\n"));
    CHECK(strstr(written.text, "\ncombat=0\n")); /* the combat switch stays, written as 0 */
    CHECK(strstr(written.text, "\n#key_jump=space,pad_a\n")); /* how to bind a key */
}

TEST(written_float_is_the_shortest_that_reads_back) {
    Settings s = default_settings();
    Capture written;
    s.cells_per_metre = 12.7f;
    /* 12.7, not 12.6999998 */
    CHECK(write_settings(&s, &written) && strstr(written.text, "\ncells_per_metre=12.7\n"));
    s.cells_per_metre = 1.0f + 1e-6f;
    /* all nine digits when six do not read back */
    CHECK(write_settings(&s, &written) && strstr(written.text, "\ncells_per_metre=1.00000095\n"));
}

TEST(save_writes_a_file_that_loads_back) {
    const char *path = test_tmp_path("settings.cfg");
    Settings s = default_settings(), loaded = default_settings();
    SettingRows rows = every_row();
    CHECK(apply(&s, EVERY_KEY_CHANGED) == 0);                 /* fixture */
    CHECK(write_bytes(path, "seed=1\n", strlen("seed=1\n"))); /* fixture: an older file */
    CHECK(settings_save(&s, &rows, path, NULL));              /* save over it */
    /* the saved file loads back without a warning */
    CHECK(settings_load(&loaded, path, NULL) == 0 && same_settings(&s, &loaded));
    CHECK(!file_exists(TEMP("settings.cfg"))); /* the temporary file is gone */
}

TEST(failed_save_reports_and_leaves_no_file) {
    const char *path = test_tmp_path("directory");
    Settings s = default_settings();
    SettingRows rows = every_row();
    Capture warnings;
    mkdir(path, S_IRWXU);
    bool saved = settings_save(&s, &rows, path, capture_open(&warnings));
    capture_close(&warnings);
    CHECK(!saved && !file_exists(TEMP("directory"))); /* false, and no temporary file is left */
    char expected[LINE_CHARS];
    snprintf(expected, sizeof expected, "%s: cannot save", path);
    /* the reason names the path */
    CHECK(strncmp(warnings.text, expected, strlen(expected)) == 0);
}

TEST(save_on_a_full_disk_keeps_the_old_file) {
    const char *path = test_tmp_path("settings.cfg");
    Settings s = default_settings();
    SettingRows rows = every_row();
    CHECK(write_bytes(path, "seed=11\n", strlen("seed=11\n"))); /* fixture: the old file */
    CHECK(symlink(FULL_DISK, TEMP("settings.cfg")) == 0); /* fixture: no room for the new one */
    CHECK(!settings_save(&s, &rows, path, NULL));         /* the save reports it */
    CHECK(file_holds(path, "seed=11\n"));                 /* the old file is as it was */
    CHECK(!file_exists(TEMP("settings.cfg")));
}

TEST(save_changes_the_lines_of_the_changed_rows_only) {
    const char *path = test_tmp_path("settings.cfg");
    static const char OLD[] = "\xEF\xBB\xBF# my file\r\n\nkey_jump=j\n  seed = 9\nview = SIDE\r\n"
                              "fullscreen=yes\nfb_width=wide\nseed=11\nseee=3\njunk";
    static const char NEW[] = "\xEF\xBB\xBF# my file\r\n\nkey_jump=j\nseed=12\nview = SIDE\r\n"
                              "fullscreen=yes\nfb_width=wide\nseee=3\njunk";
    Settings s = default_settings();
    SettingRows rows = only_row("seed");
    s.seed = 12;
    REQUIRE(write_bytes(path, OLD, strlen(OLD)));
    CHECK(settings_save(&s, &rows, path, NULL) && file_holds(path, NEW));
    CHECK(settings_save(&s, &rows, path, NULL) && file_holds(path, NEW));
}

TEST(save_keeps_the_line_ending_of_the_line_it_changes) {
    const char *path = test_tmp_path("settings.cfg");
    Settings s = default_settings();
    SettingRows rows = only_row("seed");
    REQUIRE(write_bytes(path, "seed=1\r\nview=side\r\n", strlen("seed=1\r\nview=side\r\n")));
    CHECK(settings_save(&s, &rows, path, NULL));
    CHECK(file_holds(path, "seed=7\r\nview=side\r\n"));
}

TEST(save_adds_a_changed_key_the_file_does_not_have) {
    const char *path = test_tmp_path("settings.cfg");
    Settings s = default_settings();
    SettingRows rows = only_row("fullscreen");
    s.fullscreen = false;
    s.seed = 99; /* different from the file, but not changed in the menu */
    REQUIRE(write_bytes(path, "seed=7\n", strlen("seed=7\n")));
    CHECK(settings_save(&s, &rows, path, NULL));
    CHECK(file_holds(path, "seed=7\n\n# fullscreen (1 or 0 (also true/false, yes/no, on/off); "
                           "default 1)\nfullscreen=0\n"));
}

TEST(save_without_a_file_writes_the_defaults_and_the_changed_rows) {
    const char *path = test_tmp_path("settings.cfg");
    Settings s = default_settings(), loaded = default_settings();
    SettingRows rows = only_row("cells_per_metre");
    s.cells_per_metre = 12.0f;
    s.fullscreen = false; /* a one-run flag: not the menu's */
    CHECK(settings_save(&s, &rows, path, NULL));
    CHECK_INT(settings_load(&loaded, path, NULL), 0);
    CHECK_NEAR(loaded.cells_per_metre, 12.0f, 0.0);
    CHECK(loaded.fullscreen);
}

TEST(save_does_not_replace_a_file_it_cannot_read) {
    const char *path = test_tmp_path("settings.cfg");
    Settings s = default_settings();
    SettingRows rows = every_row();
    char *text = calloc(TOO_LARGE_BYTES, 1);
    REQUIRE(text);
    CHECK(write_bytes(path, text, TOO_LARGE_BYTES)); /* fixture file, too large to read */
    CHECK(!settings_save(&s, &rows, path, NULL) &&
          !file_exists(TEMP("settings.cfg"))); /* refused */
    struct stat status;
    CHECK(stat(path, &status) == 0 && status.st_size == TOO_LARGE_BYTES); /* and left alone */
    free(text);
}

TEST(load_without_a_file_changes_nothing) {
    Settings s = default_settings();
    s.seed = 99;
    /* no warning, values kept */
    CHECK(settings_load(&s, test_tmp_path("no-such-settings.cfg"), NULL) == 0 && s.seed == 99);
}

TEST(load_reads_bom_crlf_and_a_long_comment) {
    const char *path = test_tmp_path("settings.cfg");
    Settings s = default_settings();
    char text[LONG_COMMENT_CHARS + 256] = "\xEF\xBB\xBF"
                                          "seed=11\r\n# ";
    memset(text + strlen(text), 'x', LONG_COMMENT_CHARS);
    strcat(text, "\r\nview=side\r\nfb_width=wide\r\n");
    CHECK(write_bytes(path, text, strlen(text))); /* fixture file */
    Capture warnings;
    int32_t count = settings_load(&s, path, capture_open(&warnings));
    capture_close(&warnings);
    char expected[LINE_CHARS];
    snprintf(expected, sizeof expected,
             "%s:4: fb_width: \"wide\" is not a whole number from 320 to 7680; "
             "using the default 1920\n",
             path);
    CHECK(s.seed == 11 && s.view == VIEW_SIDE); /* the lines around the long comment are read */
    /* the warning names the path and the line */
    CHECK(count == 1 && strcmp(warnings.text, expected) == 0);
}

TEST(load_warns_when_the_path_cannot_be_read) {
    Settings s = default_settings(), unchanged = default_settings();
    Capture warnings;
    int32_t count = settings_load(&s, DIRECTORY_NOT_FILE, capture_open(&warnings));
    capture_close(&warnings);
    CHECK(count == 1 && same_settings(&s, &unchanged)); /* one warning, values kept */
    /* one line that starts with the path */
    CHECK(strncmp(warnings.text, DIRECTORY_NOT_FILE ": ", strlen(DIRECTORY_NOT_FILE ": ")) == 0 &&
          strchr(warnings.text, '\n') == warnings.text + strlen(warnings.text) - 1);
}

TEST(load_does_not_read_an_oversized_file) {
    const char *path = test_tmp_path("settings.cfg");
    Settings s = default_settings(), unchanged = default_settings();
    char *text = malloc(TOO_LARGE_BYTES);
    REQUIRE(text);
    memset(text, '\n', TOO_LARGE_BYTES);
    memcpy(text, "seed=11", strlen("seed=11"));
    CHECK(write_bytes(path, text, TOO_LARGE_BYTES)); /* fixture file */
    /* one warning, not even its first line is applied */
    CHECK(settings_load(&s, path, NULL) == 1 && same_settings(&s, &unchanged));
    free(text);
}

TEST(fuzz_always_leaves_allowed_values) {
    Settings s = default_settings();
    Capture written;
    CHECK(write_settings(&s, &written)); /* fixture: the keys come from a written file */
    Keys keys = keys_of(written.text);
    Rng rng;
    rng_seed(&rng, FUZZ_SEED);
    bool always_allowed = keys.count > 0;
    int32_t clean_rounds = 0;
    for (int32_t round = 0; round < FUZZ_ROUNDS && always_allowed; round++) {
        char text[FUZZ_TEXT_CHARS];
        SettingsText fuzz = { text, fuzz_text(&rng, &keys, text), "fuzz" };
        clean_rounds += settings_parse(&s, fuzz, NULL) == 0;
        always_allowed = holds_allowed_values(&s);
    }
    /* after every random text the settings are ones the parser itself takes */
    CHECK(always_allowed);
    CHECK(clean_rounds > 0 && clean_rounds < FUZZ_ROUNDS); /* the fuzz mixes good and bad texts */
}

static bool write_bytes(const char *path, const char *bytes, size_t len) {
    FILE *file = fopen(path, "wb");
    if (!file) {
        return false;
    }
    bool written = fwrite(bytes, 1, len, file) == len;
    return fclose(file) == 0 && written;
}

static bool file_holds(const char *path, const char *text) {
    char bytes[FILE_TEXT_CHARS] = { 0 };
    FILE *file = fopen(path, "rb");
    size_t len = file ? fread(bytes, 1, sizeof bytes - 1, file) : 0;
    if (file) {
        fclose(file);
    }
    return len == strlen(text) && memcmp(bytes, text, len) == 0;
}

static bool file_exists(const char *path) {
    FILE *file = fopen(path, "rb");
    if (file) {
        fclose(file);
    }
    return file != NULL;
}

/* Allowed means: written out and parsed again, no line is rejected and nothing moves. */
static bool holds_allowed_values(const Settings *s) {
    Settings read_back = default_settings();
    Capture written;
    return write_settings(s, &written) && apply(&read_back, written.text) == 0 &&
           same_settings(s, &read_back);
}

static Keys keys_of(const char *written) {
    Keys keys = { .count = 0 };
    for (const char *line = written; line && keys.count < FUZZ_KEYS_MAX;
         line = strchr(line, '\n')) {
        line += *line == '\n';
        const char *equals = line + strcspn(line, "=\n");
        if (*line != '#' && *equals == '=') {
            keys.at[keys.count] = line;
            keys.len[keys.count++] = (size_t)(equals - line);
        }
    }
    return keys;
}

/* Up to FUZZ_LINES_MAX lines into `out` (FUZZ_TEXT_CHARS); returns the length. */
static size_t fuzz_text(Rng *rng, const Keys *keys, char *out) {
    size_t len = 0;
    int32_t lines = 1 + (int32_t)(rng_u32(rng) % FUZZ_LINES_MAX);
    for (int32_t i = 0; i < lines; i++) {
        len += fuzz_line(rng, keys, out + len);
    }
    return len;
}

/* Noise, or a real key with a nasty, a number-like or a random-byte value. */
static size_t fuzz_line(Rng *rng, const Keys *keys, char *out) {
    static const char NUMBER_LIKE[] = "0123456789+-.eEnaif xXpP";
    uint32_t key = rng_u32(rng) % keys->count, shape = rng_u32(rng) % 4;
    size_t len = 0;
    if (shape != 0) {
        len = (size_t)sprintf(out, "%.*s=", (int)keys->len[key], keys->at[key]);
    }
    if (shape == 1) {
        size_t pick = rng_u32(rng) % (sizeof FUZZ_VALUES / sizeof FUZZ_VALUES[0]);
        len += (size_t)sprintf(out + len, "%s", FUZZ_VALUES[pick]);
    } else {
        size_t value_len = rng_u32(rng) % FUZZ_VALUE_CHARS;
        for (size_t i = 0; i < value_len; i++) {
            uint32_t r = rng_u32(rng);
            out[len++] = shape == 2 ? NUMBER_LIKE[r % (sizeof NUMBER_LIKE - 1)] : (char)(r >> 8);
        }
    }
    out[len++] = rng_u32(rng) % 8 ? '\n' : '\r';
    return len;
}
