/* settings: the written file, saving, loading and a fuzz of the parser. Files
 * are written under build/ by these tests; the owner's settings.cfg is never
 * opened. */
#include "selftest.h"

#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "check.h"
#include "rng.h"
#include "settings.h"
#include "settings_fixture.h"

#define TEST_FILE "build/test-settings.cfg"
#define TEST_FILE_TEMP TEST_FILE ".tmp"
#define MISSING_FILE "build/no-such-settings.cfg"
#define TEST_DIRECTORY "build/test-settings-directory"
#define TEST_DIRECTORY_TEMP TEST_DIRECTORY ".tmp"
#define DIRECTORY_NOT_FILE "build"
#define FULL_DISK "/dev/full" /* every write to it fails with "no space left" */
#define FILE_TEXT_CHARS 1024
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

static int32_t test_written_file_reads_back_to_the_same_settings(void);
static int32_t test_written_file_carries_label_range_and_default(void);
static int32_t test_written_float_is_the_shortest_that_reads_back(void);
static int32_t test_save_writes_a_file_that_loads_back(void);
static int32_t test_failed_save_reports_and_leaves_no_file(void);
static int32_t test_save_on_a_full_disk_keeps_the_old_file(void);
static int32_t test_save_keeps_every_line_that_is_not_its_own(void);
static int32_t test_save_adds_only_missing_keys_that_were_changed(void);
static int32_t test_save_does_not_replace_a_file_it_cannot_read(void);
static int32_t test_load_without_a_file_changes_nothing(void);
static int32_t test_load_reads_bom_crlf_and_a_long_comment(void);
static int32_t test_load_warns_when_the_path_cannot_be_read(void);
static int32_t test_load_does_not_read_an_oversized_file(void);
static int32_t test_fuzz_always_leaves_allowed_values(void);

static bool write_bytes(const char *path, const char *bytes, size_t len);
static bool file_exists(const char *path);
static bool file_holds(const char *path, const char *text);
static bool holds_allowed_values(const Settings *s);
static Keys keys_of(const char *written);
static size_t fuzz_text(Rng *rng, const Keys *keys, char *out);
static size_t fuzz_line(Rng *rng, const Keys *keys, char *out);

int32_t test_settings_file_run(void) {
    return test_written_file_reads_back_to_the_same_settings() +
           test_written_file_carries_label_range_and_default() +
           test_written_float_is_the_shortest_that_reads_back() +
           test_save_writes_a_file_that_loads_back() +
           test_failed_save_reports_and_leaves_no_file() +
           test_save_on_a_full_disk_keeps_the_old_file() +
           test_save_keeps_every_line_that_is_not_its_own() +
           test_save_adds_only_missing_keys_that_were_changed() +
           test_save_does_not_replace_a_file_it_cannot_read() +
           test_load_without_a_file_changes_nothing() +
           test_load_reads_bom_crlf_and_a_long_comment() +
           test_load_warns_when_the_path_cannot_be_read() +
           test_load_does_not_read_an_oversized_file() + test_fuzz_always_leaves_allowed_values();
}

static int32_t test_written_file_reads_back_to_the_same_settings(void) {
    int32_t failures = 0;
    Settings s = default_settings(), read_back = default_settings();
    Capture written;
    CHECK(apply(&s, EVERY_KEY_CHANGED) == 0 && s.fb_w == 1280 && s.combat, "fixture");
    CHECK(write_settings(&s, &written), "write");
    CHECK(apply(&read_back, written.text) == 0, "the written file parses without a warning");
    CHECK(read_back.fb_w == 1280 && read_back.fb_h == 720 && read_back.cell_w == 12 &&
              read_back.cell_h == 24 && read_back.cells_per_metre == 12.7f,
          "sizes and scale");
    CHECK(!read_back.fullscreen && read_back.view == VIEW_SIDE && read_back.seed == 2026 &&
              read_back.combat,
          "switches, view and seed");
    return failures;
}

static int32_t test_written_file_carries_label_range_and_default(void) {
    int32_t failures = 0;
    Settings s = default_settings();
    Capture written;
    CHECK(write_settings(&s, &written) && written.text[0] == '#', "starts with a comment header");
    CHECK(strstr(written.text, "\n# framebuffer width, pixels (a whole number from 320 to 7680; "
                               "default 1920)\nfb_width=1920\n"),
          "an int row: label, range, default, then key=value");
    CHECK(strstr(written.text, "(one of topdown|side; default topdown)\nview=topdown\n"),
          "the view row lists its words");
    CHECK(strstr(written.text, "\ncombat=0\n"), "the combat switch stays, written as 0");
    return failures;
}

static int32_t test_written_float_is_the_shortest_that_reads_back(void) {
    int32_t failures = 0;
    Settings s = default_settings();
    Capture written;
    s.cells_per_metre = 12.7f;
    CHECK(write_settings(&s, &written) && strstr(written.text, "\ncells_per_metre=12.7\n"),
          "12.7, not 12.6999998");
    s.cells_per_metre = 1.0f + 1e-6f;
    CHECK(write_settings(&s, &written) && strstr(written.text, "\ncells_per_metre=1.00000095\n"),
          "all nine digits when six do not read back");
    return failures;
}

static int32_t test_save_writes_a_file_that_loads_back(void) {
    int32_t failures = 0;
    Settings s = default_settings(), loaded = default_settings();
    CHECK(apply(&s, EVERY_KEY_CHANGED) == 0, "fixture");
    CHECK(write_bytes(TEST_FILE, "seed=1\n", strlen("seed=1\n")), "fixture: an older file");
    CHECK(settings_save(&s, TEST_FILE, NULL), "save over it");
    CHECK(settings_load(&loaded, TEST_FILE, NULL) == 0 && same_settings(&s, &loaded),
          "the saved file loads back without a warning");
    CHECK(!file_exists(TEST_FILE_TEMP), "the temporary file is gone");
    remove(TEST_FILE);
    return failures;
}

static int32_t test_failed_save_reports_and_leaves_no_file(void) {
    int32_t failures = 0;
    Settings s = default_settings();
    Capture warnings;
    mkdir(TEST_DIRECTORY, S_IRWXU); /* a directory cannot be replaced by the saved file */
    bool saved = settings_save(&s, TEST_DIRECTORY, capture_open(&warnings));
    capture_close(&warnings);
    CHECK(!saved && !file_exists(TEST_DIRECTORY_TEMP), "false, and no temporary file is left");
    CHECK(strncmp(warnings.text, TEST_DIRECTORY ": cannot save",
                  strlen(TEST_DIRECTORY ": cannot save")) == 0,
          "the reason names the path");
    rmdir(TEST_DIRECTORY);
    return failures;
}

static int32_t test_save_on_a_full_disk_keeps_the_old_file(void) {
    int32_t failures = 0;
    Settings s = default_settings();
    CHECK(write_bytes(TEST_FILE, "seed=11\n", strlen("seed=11\n")), "fixture: the old file");
    CHECK(symlink(FULL_DISK, TEST_FILE_TEMP) == 0, "fixture: no room for the new one");
    CHECK(!settings_save(&s, TEST_FILE, NULL), "the save reports it");
    CHECK(file_holds(TEST_FILE, "seed=11\n"), "the old file is as it was");
    remove(TEST_FILE_TEMP);
    remove(TEST_FILE);
    return failures;
}

static int32_t test_save_keeps_every_line_that_is_not_its_own(void) {
    int32_t failures = 0;
    static const char OLD[] = "# my file\r\n\nkey_jump=j\n  seed = 9\nview=side\r\n"
                              "# seed=1 was nice\npad_deadzone=0.4\nseed=11\nseee=3\njunk";
    static const char NEW[] = "# my file\r\n\nkey_jump=j\nseed=12\nview=topdown\r\n"
                              "# seed=1 was nice\npad_deadzone=0.4\nseee=3\njunk\n";
    Settings s = default_settings();
    s.seed = 12;
    CHECK(write_bytes(TEST_FILE, OLD, strlen(OLD)), "fixture file");
    CHECK(settings_save(&s, TEST_FILE, NULL) && file_holds(TEST_FILE, NEW),
          "comments, other modules' keys and typos stay in place; a repeated key goes");
    CHECK(settings_save(&s, TEST_FILE, NULL) && file_holds(TEST_FILE, NEW),
          "saving again changes nothing");
    remove(TEST_FILE);
    return failures;
}

static int32_t test_save_adds_only_missing_keys_that_were_changed(void) {
    int32_t failures = 0;
    Settings s = default_settings();
    s.fullscreen = false;
    CHECK(write_bytes(TEST_FILE, "seed=7\n", strlen("seed=7\n")), "fixture file");
    CHECK(settings_save(&s, TEST_FILE, NULL) &&
              file_holds(TEST_FILE, "seed=7\n\n# fullscreen (1 or 0 (also true/false, yes/no, "
                                    "on/off); default 1)\nfullscreen=0\n"),
          "the short file stays short: one new key, with its comment");
    remove(TEST_FILE);
    return failures;
}

static int32_t test_save_does_not_replace_a_file_it_cannot_read(void) {
    int32_t failures = 0;
    Settings s = default_settings();
    char *text = calloc(TOO_LARGE_BYTES, 1);
    if (!text) {
        CHECK(false, "fixture allocation");
        return failures;
    }
    CHECK(write_bytes(TEST_FILE, text, TOO_LARGE_BYTES), "fixture file, too large to read");
    CHECK(!settings_save(&s, TEST_FILE, NULL) && !file_exists(TEST_FILE_TEMP), "refused");
    struct stat status;
    CHECK(stat(TEST_FILE, &status) == 0 && status.st_size == TOO_LARGE_BYTES, "and left alone");
    remove(TEST_FILE);
    free(text);
    return failures;
}

static int32_t test_load_without_a_file_changes_nothing(void) {
    int32_t failures = 0;
    Settings s = default_settings();
    s.seed = 99;
    CHECK(settings_load(&s, MISSING_FILE, NULL) == 0 && s.seed == 99, "no warning, values kept");
    return failures;
}

static int32_t test_load_reads_bom_crlf_and_a_long_comment(void) {
    int32_t failures = 0;
    Settings s = default_settings();
    char text[LONG_COMMENT_CHARS + 256] = "\xEF\xBB\xBF"
                                          "seed=11\r\n# ";
    memset(text + strlen(text), 'x', LONG_COMMENT_CHARS);
    strcat(text, "\r\nview=side\r\nfb_width=wide\r\n");
    CHECK(write_bytes(TEST_FILE, text, strlen(text)), "fixture file");
    Capture warnings;
    int32_t count = settings_load(&s, TEST_FILE, capture_open(&warnings));
    capture_close(&warnings);
    CHECK(s.seed == 11 && s.view == VIEW_SIDE, "the lines around the long comment are read");
    CHECK(count == 1 && strcmp(warnings.text, TEST_FILE ":4: fb_width: \"wide\" is not a whole "
                                                        "number from 320 to 7680; "
                                                        "using the default 1920\n") == 0,
          "the warning names the path and the line");
    remove(TEST_FILE);
    return failures;
}

static int32_t test_load_warns_when_the_path_cannot_be_read(void) {
    int32_t failures = 0;
    Settings s = default_settings(), unchanged = default_settings();
    Capture warnings;
    int32_t count = settings_load(&s, DIRECTORY_NOT_FILE, capture_open(&warnings));
    capture_close(&warnings);
    CHECK(count == 1 && same_settings(&s, &unchanged), "one warning, values kept");
    CHECK(strncmp(warnings.text, DIRECTORY_NOT_FILE ": ", strlen(DIRECTORY_NOT_FILE ": ")) == 0 &&
              strchr(warnings.text, '\n') == warnings.text + strlen(warnings.text) - 1,
          "one line that starts with the path");
    return failures;
}

static int32_t test_load_does_not_read_an_oversized_file(void) {
    int32_t failures = 0;
    Settings s = default_settings(), unchanged = default_settings();
    char *text = malloc(TOO_LARGE_BYTES);
    if (!text) {
        CHECK(false, "fixture allocation");
        return failures;
    }
    memset(text, '\n', TOO_LARGE_BYTES);
    memcpy(text, "seed=11", strlen("seed=11"));
    CHECK(write_bytes(TEST_FILE, text, TOO_LARGE_BYTES), "fixture file");
    CHECK(settings_load(&s, TEST_FILE, NULL) == 1 && same_settings(&s, &unchanged),
          "one warning, not even its first line is applied");
    remove(TEST_FILE);
    free(text);
    return failures;
}

static int32_t test_fuzz_always_leaves_allowed_values(void) {
    int32_t failures = 0;
    Settings s = default_settings();
    Capture written;
    CHECK(write_settings(&s, &written), "fixture: the keys come from a written file");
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
    CHECK(always_allowed, "after every random text the settings are ones the parser itself takes");
    CHECK(clean_rounds > 0 && clean_rounds < FUZZ_ROUNDS, "the fuzz mixes good and bad texts");
    return failures;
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
