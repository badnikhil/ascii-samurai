/* settings: what the parser takes, what it rejects and what it says. Every
 * text is parsed from memory, never from the owner's settings.cfg. */
#include "selftest.h"

#include <string.h>

#include "check.h"
#include "settings.h"
#include "settings_fixture.h"
#include "view.h"

#define LINE_CHARS 128
#define LONG_LINE_CHARS 5000
#define LONG_TEXT_CHARS (LONG_LINE_CHARS + LINE_CHARS)
#define JUNK_LINES 1000
#define WARNING_MAX_CHARS 200 /* however long the offending line is */

static const char *const NOT_WHOLE_NUMBERS[] = { "",    "abc",   "1280x",  "1280.5", "0x500",
                                                 "1e3", "12 80", "--1280", "wide" };
static const char *const WHOLE_NUMBERS_OUT_OF_RANGE[] = {
    "319", "7681", "0", "-1920", "2147483648", "99999999999999999999", "-99999999999999999999"
};
static const char *const FB_HEIGHTS_OUT_OF_RANGE[] = { "199", "4321", "0" };
static const char *const CELL_HEIGHTS_OUT_OF_RANGE[] = { "2", "130", "0" };
static const char *const OFF_THE_CELL_STEP[] = { "7", "13", "63" };
static const char *const NOT_FINITE_NUMBERS[] = { "nan",  "NaN",      "-nan",  "inf",   "-inf",
                                                  "INF",  "infinity", "1e999", "",      "abc",
                                                  "8.5x", "8,5",      "8..5",  "8.5 2", "0x8" };
static const char *const NUMBERS_OUT_OF_RANGE[] = { "0", "0.99", "-8", "64.5", "1e30", "-1e30" };
static const char *const NOT_BOOLEANS[] = { "", "2", "-1", "maybe", "truee", "o", "1.0", "y" };
static const char *const NOT_VIEWS[] = { "", "diagonal", "top", "sides", "topdown|side", "1" };

static int32_t test_defaults_are_the_documented_ones(void);
static int32_t test_bool_takes_every_spelling(void);
static int32_t test_int_takes_whole_numbers(void);
static int32_t test_float_takes_decimals_and_exponents(void);
static int32_t test_view_words_are_the_view_names(void);
static int32_t test_combat_toggle_switches_on(void);
static int32_t test_spaces_around_key_and_value_are_ignored(void);
static int32_t test_comments_and_blank_lines_are_skipped(void);
static int32_t test_crlf_line_endings(void);
static int32_t test_byte_order_mark_is_skipped(void);
static int32_t test_last_line_needs_no_newline(void);
static int32_t test_long_comment_is_skipped(void);
static int32_t test_long_bad_line_costs_one_short_warning(void);
static int32_t test_unknown_key_warns_and_changes_nothing(void);
static int32_t test_line_without_equals_warns(void);
static int32_t test_int_rejects_what_is_not_a_whole_number(void);
static int32_t test_int_out_of_range_is_rejected_not_clamped(void);
static int32_t test_heights_out_of_range_are_rejected(void);
static int32_t test_cell_size_off_the_fine_scale_is_rejected(void);
static int32_t test_float_rejects_nan_inf_and_junk(void);
static int32_t test_float_out_of_range_is_rejected_not_clamped(void);
static int32_t test_bool_rejects_other_words(void);
static int32_t test_view_rejects_other_words(void);
static int32_t test_control_bytes_in_a_value_are_rejected(void);
static int32_t test_longest_value_is_one_below_the_limit(void);
static int32_t test_junk_file_costs_a_page_of_warnings(void);
static int32_t test_overlong_value_is_rejected_not_cut(void);
static int32_t test_owner_example_gives_three_warnings(void);
static int32_t test_duplicate_key_last_line_wins_with_a_warning(void);
static int32_t test_bad_last_line_of_a_key_gives_the_default(void);
static int32_t test_parse_line_takes_an_argument_style_line(void);

static int32_t rejects_each(const char *key, const char *good, const char *const *bad, size_t n);
static size_t long_line(char *out, const char *head, const char *tail);

int32_t test_settings_run(void) {
    return test_defaults_are_the_documented_ones() + test_bool_takes_every_spelling() +
           test_int_takes_whole_numbers() + test_float_takes_decimals_and_exponents() +
           test_view_words_are_the_view_names() + test_combat_toggle_switches_on() +
           test_spaces_around_key_and_value_are_ignored() +
           test_comments_and_blank_lines_are_skipped() + test_crlf_line_endings() +
           test_byte_order_mark_is_skipped() + test_last_line_needs_no_newline() +
           test_long_comment_is_skipped() + test_long_bad_line_costs_one_short_warning() +
           test_unknown_key_warns_and_changes_nothing() + test_line_without_equals_warns() +
           test_int_rejects_what_is_not_a_whole_number() +
           test_int_out_of_range_is_rejected_not_clamped() +
           test_heights_out_of_range_are_rejected() + test_junk_file_costs_a_page_of_warnings() +
           test_longest_value_is_one_below_the_limit() +
           test_cell_size_off_the_fine_scale_is_rejected() + test_float_rejects_nan_inf_and_junk() +
           test_float_out_of_range_is_rejected_not_clamped() + test_bool_rejects_other_words() +
           test_view_rejects_other_words() + test_control_bytes_in_a_value_are_rejected() +
           test_overlong_value_is_rejected_not_cut() + test_owner_example_gives_three_warnings() +
           test_duplicate_key_last_line_wins_with_a_warning() +
           test_bad_last_line_of_a_key_gives_the_default() +
           test_parse_line_takes_an_argument_style_line();
}

static int32_t test_defaults_are_the_documented_ones(void) {
    int32_t failures = 0;
    Settings s = default_settings();
    CHECK(s.fb_w == 1920 && s.fb_h == 1080, "a 1920x1080 framebuffer");
    CHECK(s.cell_w == 6 && s.cell_h == 12 && s.cells_per_metre == 16.0f,
          "6x12 cells, 16 per metre");
    CHECK(s.fullscreen && s.view == VIEW_TOPDOWN && s.seed == 7, "fullscreen, top-down, seed 7");
    CHECK(!s.combat, "combat is off until asked for");
    return failures;
}

static int32_t test_bool_takes_every_spelling(void) {
    int32_t failures = 0;
    const char *const on[] = { "1", "true", "yes", "on", "TRUE", "Yes", "oN" };
    const char *const off[] = { "0", "false", "no", "off", "FALSE", "No", "oFF" };
    for (size_t i = 0; i < sizeof on / sizeof on[0]; i++) {
        Settings s = default_settings();
        char line[LINE_CHARS];
        snprintf(line, sizeof line, "combat=%s", on[i]);
        CHECK(apply(&s, line) == 0 && s.combat, on[i]);
        snprintf(line, sizeof line, "combat=%s", off[i]);
        CHECK(apply(&s, line) == 0 && !s.combat, off[i]);
    }
    return failures;
}

static int32_t test_int_takes_whole_numbers(void) {
    int32_t failures = 0;
    Settings s = default_settings();
    CHECK(apply(&s, "fb_width=7680") == 0 && s.fb_w == 7680, "the top of the range");
    CHECK(apply(&s, "fb_width=320") == 0 && s.fb_w == 320, "the bottom of the range");
    CHECK(apply(&s, "fb_width=+1280") == 0 && s.fb_w == 1280, "a plus sign");
    CHECK(apply(&s, "fb_width=001280") == 0 && s.fb_w == 1280, "leading zeros stay decimal");
    CHECK(apply(&s, "seed=2147483647") == 0 && s.seed == (uint32_t)INT32_MAX, "the largest seed");
    CHECK(apply(&s, "seed=0") == 0 && s.seed == 0, "the smallest seed");
    return failures;
}

static int32_t test_float_takes_decimals_and_exponents(void) {
    int32_t failures = 0;
    Settings s = default_settings();
    CHECK(apply(&s, "cells_per_metre=12.5") == 0 && s.cells_per_metre == 12.5f, "a decimal");
    CHECK(apply(&s, "cells_per_metre=8") == 0 && s.cells_per_metre == 8.0f, "a whole number");
    CHECK(apply(&s, "cells_per_metre=6.4e1") == 0 && s.cells_per_metre == 64.0f,
          "an exponent, the top of the range");
    CHECK(apply(&s, "cells_per_metre=1.0") == 0 && s.cells_per_metre == 1.0f, "the bottom");
    return failures;
}

static int32_t test_view_words_are_the_view_names(void) {
    int32_t failures = 0;
    CHECK(sizeof(ViewKind) == sizeof(int32_t), "an enum row stores an int-sized enum");
    for (int32_t kind = 0; kind < VIEW_KIND_COUNT; kind++) {
        Settings s = default_settings();
        char line[LINE_CHARS];
        snprintf(line, sizeof line, "view=%s", view_of((ViewKind)kind)->name);
        CHECK(apply(&s, line) == 0 && s.view == (ViewKind)kind, line);
    }
    Settings s = default_settings();
    CHECK(apply(&s, "view=SIDE") == 0 && s.view == VIEW_SIDE, "letter case is ignored");
    return failures;
}

static int32_t test_combat_toggle_switches_on(void) {
    int32_t failures = 0;
    Settings s = default_settings();
    CHECK(apply(&s, "combat=1") == 0 && s.combat, "combat=1");
    CHECK(apply(&s, "combat=0") == 0 && !s.combat, "combat=0");
    return failures;
}

static int32_t test_spaces_around_key_and_value_are_ignored(void) {
    int32_t failures = 0;
    Settings s = default_settings();
    CHECK(apply(&s, "  seed \t=  42  \n") == 0 && s.seed == 42, "spaces and tabs");
    return failures;
}

static int32_t test_comments_and_blank_lines_are_skipped(void) {
    int32_t failures = 0;
    Settings s = default_settings(), unchanged = default_settings();
    CHECK(apply(&s, "# seed=9\n\n   \n\t# indented comment\n#\n") == 0, "no warning");
    CHECK(same_settings(&s, &unchanged), "nothing changed");
    return failures;
}

static int32_t test_crlf_line_endings(void) {
    int32_t failures = 0;
    Settings s = default_settings();
    CHECK(apply(&s, "seed=42\r\n# note\r\n\r\nview=side\r\nfullscreen=off\r\n") == 0, "no warning");
    CHECK(s.seed == 42 && s.view == VIEW_SIDE && !s.fullscreen, "every line is read");
    return failures;
}

static int32_t test_byte_order_mark_is_skipped(void) {
    int32_t failures = 0;
    Settings s = default_settings();
    CHECK(apply(&s, "\xEF\xBB\xBF"
                    "seed=42\n") == 0 &&
              s.seed == 42,
          "the first line is read");
    return failures;
}

static int32_t test_last_line_needs_no_newline(void) {
    int32_t failures = 0;
    Settings s = default_settings();
    CHECK(apply(&s, "seed=42\nview=side") == 0 && s.view == VIEW_SIDE, "the last line is read");
    return failures;
}

static int32_t test_long_comment_is_skipped(void) {
    int32_t failures = 0;
    Settings s = default_settings();
    char text[LONG_TEXT_CHARS];
    SettingsText named = { text, long_line(text, "# ", "\nseed=42\n"), TEST_NAME };
    CHECK(settings_parse(&s, named, NULL) == 0 && s.seed == 42,
          "the line after a 5000-character comment");
    return failures;
}

static int32_t test_long_bad_line_costs_one_short_warning(void) {
    int32_t failures = 0;
    Settings s = default_settings(), unchanged = default_settings();
    char text[LONG_TEXT_CHARS];
    SettingsText named = { text, long_line(text, "fb_width=", "\nseed=42\n"), TEST_NAME };
    Capture warnings;
    CHECK(apply(&s, "fb_width=1280") == 0, "fixture: away from the default");
    CHECK(apply_capturing(&s, named, &warnings) == 1 && s.fb_w == unchanged.fb_w,
          "a 5000-digit value: one warning, the default");
    CHECK(s.seed == 42, "the next line is still read");
    CHECK(strlen(warnings.text) < WARNING_MAX_CHARS, "the warning does not repeat the whole line");
    CHECK(strchr(warnings.text, '\n') == warnings.text + strlen(warnings.text) - 1, "one line");
    return failures;
}

static int32_t test_unknown_key_warns_and_changes_nothing(void) {
    int32_t failures = 0;
    Settings s = default_settings(), unchanged = default_settings();
    const char text[] = "# a typo\nseee=9\n";
    Capture warnings;
    SettingsText named = { text, sizeof text - 1, TEST_NAME };
    CHECK(apply_capturing(&s, named, &warnings) == 1, "one warning");
    CHECK(strcmp(warnings.text, TEST_NAME ":2: unknown key \"seee\"; line ignored\n") == 0,
          "the warning names the file, the line and the key");
    CHECK(apply(&s, "SEED=9") == 1 && apply(&s, "=9") == 1, "keys are exact");
    CHECK(apply(&s, "seeds=9") == 1 && apply(&s, "see=9") == 1, "not a prefix match");
    CHECK(same_settings(&s, &unchanged), "none of them set anything");
    return failures;
}

static int32_t test_line_without_equals_warns(void) {
    int32_t failures = 0;
    Settings s = default_settings(), unchanged = default_settings();
    const char text[] = "\nseed 9\n";
    Capture warnings;
    SettingsText named = { text, sizeof text - 1, TEST_NAME };
    CHECK(apply_capturing(&s, named, &warnings) == 1 && same_settings(&s, &unchanged),
          "one warning, nothing set");
    CHECK(strcmp(warnings.text,
                 TEST_NAME ":2: expected key=value, got \"seed 9\"; line ignored\n") == 0,
          "the warning names the file and the line and shows the text");
    return failures;
}

static int32_t test_int_rejects_what_is_not_a_whole_number(void) {
    return rejects_each("fb_width", "1280", NOT_WHOLE_NUMBERS,
                        sizeof NOT_WHOLE_NUMBERS / sizeof NOT_WHOLE_NUMBERS[0]);
}

static int32_t test_int_out_of_range_is_rejected_not_clamped(void) {
    return rejects_each("fb_width", "1280", WHOLE_NUMBERS_OUT_OF_RANGE,
                        sizeof WHOLE_NUMBERS_OUT_OF_RANGE / sizeof WHOLE_NUMBERS_OUT_OF_RANGE[0]);
}

static int32_t test_heights_out_of_range_are_rejected(void) {
    return rejects_each("fb_height", "720", FB_HEIGHTS_OUT_OF_RANGE,
                        sizeof FB_HEIGHTS_OUT_OF_RANGE / sizeof FB_HEIGHTS_OUT_OF_RANGE[0]) +
           rejects_each("cell_height", "24", CELL_HEIGHTS_OUT_OF_RANGE,
                        sizeof CELL_HEIGHTS_OUT_OF_RANGE / sizeof CELL_HEIGHTS_OUT_OF_RANGE[0]);
}

static int32_t test_longest_value_is_one_below_the_limit(void) {
    int32_t failures = 0;
    Settings s = default_settings();
    char line[LINE_CHARS + SETTING_VALUE_CHARS];
    snprintf(line, sizeof line, "seed=%0*d", SETTING_VALUE_CHARS - 1, 5);
    CHECK(apply(&s, line) == 0 && s.seed == 5, "63 digits, most of them leading zeros");
    snprintf(line, sizeof line, "seed=%0*d", SETTING_VALUE_CHARS, 5);
    CHECK(apply(&s, line) == 1 && s.seed == default_settings().seed, "64 characters: rejected");
    return failures;
}

static int32_t test_junk_file_costs_a_page_of_warnings(void) {
    int32_t failures = 0;
    Settings s = default_settings();
    char text[2 * JUNK_LINES];
    for (int32_t i = 0; i < JUNK_LINES; i++) {
        memcpy(text + 2 * i, "x\n", 2);
    }
    Capture warnings;
    SettingsText named = { text, sizeof text, TEST_NAME };
    CHECK(apply_capturing(&s, named, &warnings) == JUNK_LINES, "every bad line is counted");
    CHECK(strstr(warnings.text, TEST_NAME ":20: ") && !strstr(warnings.text, TEST_NAME ":21: "),
          "the first twenty are shown");
    CHECK(strstr(warnings.text, TEST_NAME ": 980 more problems like these\n"),
          "the rest is one line");
    return failures;
}

static int32_t test_cell_size_off_the_fine_scale_is_rejected(void) {
    int32_t failures = 0;
    Settings s = default_settings(), unchanged = default_settings();
    char line[LINE_CHARS];
    snprintf(line, sizeof line, "cell_height=%d", unchanged.cell_h + FINE_SCALE);
    CHECK(apply(&s, line) == 0 && s.cell_h == unchanged.cell_h + FINE_SCALE,
          "one step of the fine scale up is taken");
    snprintf(line, sizeof line, "cell_height=%d", unchanged.cell_h + FINE_SCALE + 1);
    CHECK(apply(&s, line) == 1 && s.cell_h == unchanged.cell_h, "between two steps is not");
    return failures + rejects_each("cell_width", "12", OFF_THE_CELL_STEP,
                                   sizeof OFF_THE_CELL_STEP / sizeof OFF_THE_CELL_STEP[0]);
}

static int32_t test_float_rejects_nan_inf_and_junk(void) {
    return rejects_each("cells_per_metre", "8", NOT_FINITE_NUMBERS,
                        sizeof NOT_FINITE_NUMBERS / sizeof NOT_FINITE_NUMBERS[0]);
}

static int32_t test_float_out_of_range_is_rejected_not_clamped(void) {
    return rejects_each("cells_per_metre", "8", NUMBERS_OUT_OF_RANGE,
                        sizeof NUMBERS_OUT_OF_RANGE / sizeof NUMBERS_OUT_OF_RANGE[0]);
}

static int32_t test_bool_rejects_other_words(void) {
    return rejects_each("fullscreen", "0", NOT_BOOLEANS,
                        sizeof NOT_BOOLEANS / sizeof NOT_BOOLEANS[0]);
}

static int32_t test_view_rejects_other_words(void) {
    return rejects_each("view", "side", NOT_VIEWS, sizeof NOT_VIEWS / sizeof NOT_VIEWS[0]);
}

static int32_t test_control_bytes_in_a_value_are_rejected(void) {
    int32_t failures = 0;
    Settings s = default_settings(), unchanged = default_settings();
    const char text[] = "seed=4\0"
                        "2\ncells_per_metre=8\0\nfb_width=12\t80\nview=side\x01\n";
    Capture warnings;
    SettingsText named = { text, sizeof text - 1, TEST_NAME };
    CHECK(apply_capturing(&s, named, &warnings) == 4, "each line with a NUL or a control byte");
    CHECK(same_settings(&s, &unchanged), "the part before the byte is not taken as the value");
    CHECK(strstr(warnings.text, TEST_NAME ":1: seed: \"4?2\" is not a whole number"),
          "the byte is shown as '?'");
    return failures;
}

static int32_t test_overlong_value_is_rejected_not_cut(void) {
    int32_t failures = 0;
    Settings s = default_settings(), unchanged = default_settings();
    char line[2 * LINE_CHARS] = "cells_per_metre=8.";
    memset(line + strlen(line), '0', LINE_CHARS);
    strcat(line, "x");
    CHECK(apply(&s, line) == 1 && s.cells_per_metre == unchanged.cells_per_metre,
          "the start of a too long value is not taken as the value");
    return failures;
}

static int32_t test_owner_example_gives_three_warnings(void) {
    int32_t failures = 0;
    Settings s = default_settings();
    char text[LONG_TEXT_CHARS];
    size_t len = long_line(text, "cells_per_metre=nan\ncell_width=0\nfullscreen=true\n# ",
                           "\nfulscreen=0\n");
    Capture warnings;
    CHECK(apply(&s, "fullscreen=0") == 0, "fixture: fullscreen off");
    int32_t count = apply_capturing(&s, (SettingsText){ text, len, "settings.cfg" }, &warnings);
    const char *expected = "settings.cfg:1: cells_per_metre: \"nan\" is not a number from 1 to 64; "
                           "using the default 16\n"
                           "settings.cfg:2: cell_width: \"0\" is not a multiple of 2 from 2 to 64; "
                           "using the default 6\n"
                           "settings.cfg:5: unknown key \"fulscreen\"; line ignored\n";
    CHECK(count == 3 && strcmp(warnings.text, expected) == 0, "three warnings naming the lines");
    CHECK(s.fullscreen && s.cells_per_metre == 16.0f && s.cell_w == 6, "fullscreen on, defaults");
    return failures;
}

static int32_t test_duplicate_key_last_line_wins_with_a_warning(void) {
    int32_t failures = 0;
    Settings s = default_settings();
    const char text[] = "view=side\nseed=5\nseed=9\n";
    Capture warnings;
    SettingsText named = { text, sizeof text - 1, TEST_NAME };
    CHECK(apply_capturing(&s, named, &warnings) == 1 && s.seed == 9, "the last line wins");
    CHECK(strcmp(warnings.text, TEST_NAME ":3: seed: already set on line 2; this line wins\n") == 0,
          "the warning names both lines");
    return failures;
}

static int32_t test_bad_last_line_of_a_key_gives_the_default(void) {
    int32_t failures = 0;
    Settings s = default_settings(), unchanged = default_settings();
    CHECK(apply(&s, "seed=5\nseed=oops\n") == 2, "a duplicate and a bad value: two warnings");
    CHECK(s.seed == unchanged.seed, "the default, not the earlier 5");
    return failures;
}

static int32_t test_parse_line_takes_an_argument_style_line(void) {
    int32_t failures = 0;
    Settings s = default_settings();
    CHECK(settings_parse_line(&s, "view=side") && s.view == VIEW_SIDE, "view=side");
    return failures;
}

/* Each bad value must cost one warning and leave the key at its default, not at `good`. */
static int32_t rejects_each(const char *key, const char *good, const char *const *bad, size_t n) {
    int32_t failures = 0;
    Settings unchanged = default_settings();
    for (size_t i = 0; i < n; i++) {
        Settings s = default_settings();
        char line[LINE_CHARS];
        snprintf(line, sizeof line, "%s=%s", key, good);
        CHECK(apply(&s, line) == 0 && !same_settings(&s, &unchanged), good);
        snprintf(line, sizeof line, "%s=%s", key, bad[i]);
        CHECK(apply(&s, line) == 1 && same_settings(&s, &unchanged), bad[i]);
    }
    return failures;
}

/* head + 5000 digits + tail into `out` (LONG_TEXT_CHARS); returns the length. */
static size_t long_line(char *out, const char *head, const char *tail) {
    size_t head_len = strlen(head), tail_len = strlen(tail);
    memcpy(out, head, head_len);
    memset(out + head_len, '1', LONG_LINE_CHARS);
    memcpy(out + head_len + LONG_LINE_CHARS, tail, tail_len);
    return head_len + LONG_LINE_CHARS + tail_len;
}
