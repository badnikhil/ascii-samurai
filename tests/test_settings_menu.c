/* settings: the rows as a menu sees them. What each row shows, and what one
 * press to the left or right does to its value. */
#include "selftest.h"

#include <string.h>

#include "check.h"
#include "settings.h"
#include "settings_fixture.h"

#define STEPS_EACH_WAY 40 /* enough to run every menu row into the end of its range */

static int32_t test_view_shows_label_value_and_menu_kind(void);
static int32_t test_step_flips_a_switch(void);
static int32_t test_step_moves_through_words_and_wraps(void);
static int32_t test_step_moves_a_number_to_the_next_multiple(void);
static int32_t test_step_stops_at_the_ends_of_the_range(void);
static int32_t test_step_leaves_locked_and_file_only_rows(void);
static int32_t test_every_stepped_value_is_one_the_parser_takes(void);
static int32_t test_copy_row_copies_that_value_only(void);

static int32_t row_of(const char *key);
static bool parser_takes(const Settings *s);

int32_t test_settings_menu_run(void) {
    return test_view_shows_label_value_and_menu_kind() + test_step_flips_a_switch() +
           test_step_moves_through_words_and_wraps() +
           test_step_moves_a_number_to_the_next_multiple() +
           test_step_stops_at_the_ends_of_the_range() +
           test_step_leaves_locked_and_file_only_rows() +
           test_every_stepped_value_is_one_the_parser_takes() +
           test_copy_row_copies_that_value_only();
}

static int32_t test_view_shows_label_value_and_menu_kind(void) {
    int32_t failures = 0;
    Settings s = default_settings();
    SettingView zoom = settings_view(&s, row_of("cells_per_metre"));
    CHECK(strcmp(zoom.label, "zoom, cells per metre") == 0 && strcmp(zoom.value, "16") == 0,
          "a row's label and its value as text");
    CHECK(zoom.menu == SETTING_LIVE, "zoom changes at once");
    CHECK(settings_view(&s, row_of("seed")).menu == SETTING_RESTART, "the seed needs a restart");
    CHECK(settings_view(&s, row_of("combat")).menu == SETTING_LOCKED, "combat is locked");
    CHECK(settings_view(&s, row_of("cell_width")).menu == SETTING_FILE_ONLY,
          "the cell size stays out of the menu: a size with no atlas would not start");
    return failures;
}

static int32_t test_step_flips_a_switch(void) {
    int32_t failures = 0;
    Settings s = default_settings();
    CHECK(settings_step(&s, row_of("fullscreen"), +1) && !s.fullscreen, "right: on to off");
    CHECK(settings_step(&s, row_of("fullscreen"), +1) && s.fullscreen, "right again: back on");
    CHECK(settings_step(&s, row_of("fullscreen"), -1) && !s.fullscreen, "left flips it too");
    return failures;
}

static int32_t test_step_moves_through_words_and_wraps(void) {
    int32_t failures = 0;
    Settings s = default_settings();
    CHECK(settings_step(&s, row_of("view"), +1) && s.view == VIEW_SIDE, "right: the next word");
    CHECK(settings_step(&s, row_of("view"), +1) && s.view == VIEW_TOPDOWN, "past the last: first");
    CHECK(settings_step(&s, row_of("view"), -1) && s.view == VIEW_SIDE, "left of the first: last");
    return failures;
}

static int32_t test_step_moves_a_number_to_the_next_multiple(void) {
    int32_t failures = 0;
    Settings s = default_settings();
    int32_t zoom = row_of("cells_per_metre");
    CHECK(settings_step(&s, zoom, +1) && s.cells_per_metre == 20.0f, "16 right: 20");
    CHECK(settings_step(&s, zoom, -1) && settings_step(&s, zoom, -1) && s.cells_per_metre == 12.0f,
          "left twice: 12");
    s.cells_per_metre = 12.5f;
    CHECK(settings_step(&s, zoom, +1) && s.cells_per_metre == 16.0f, "12.5 right: up to 16");
    s.cells_per_metre = 12.5f;
    CHECK(settings_step(&s, zoom, -1) && s.cells_per_metre == 12.0f, "12.5 left: down to 12");
    CHECK(settings_step(&s, row_of("fb_width"), -1) && s.fb_w == 1760,
          "a whole number: 1920 to 1760");
    return failures;
}

static int32_t test_step_stops_at_the_ends_of_the_range(void) {
    int32_t failures = 0;
    Settings s = default_settings();
    int32_t zoom = row_of("cells_per_metre");
    CHECK(apply(&s, "cells_per_metre=62\nfb_width=7680\nseed=0\n") == 0, "fixture");
    CHECK(settings_step(&s, zoom, +1) && s.cells_per_metre == 64.0f, "62 right: the top, 64");
    CHECK(!settings_step(&s, zoom, +1) && s.cells_per_metre == 64.0f, "at the top: no change");
    CHECK(apply(&s, "cells_per_metre=2") == 0 && settings_step(&s, zoom, -1) &&
              s.cells_per_metre == 1.0f,
          "2 left: the bottom, 1, not 0");
    CHECK(!settings_step(&s, zoom, -1) && s.cells_per_metre == 1.0f, "at the bottom: no change");
    CHECK(!settings_step(&s, row_of("fb_width"), +1) && s.fb_w == 7680,
          "a whole number at its top");
    CHECK(!settings_step(&s, row_of("seed"), -1) && s.seed == 0, "the seed at its bottom");
    return failures;
}

static int32_t test_step_leaves_locked_and_file_only_rows(void) {
    int32_t failures = 0;
    Settings s = default_settings(), unchanged = default_settings();
    CHECK(!settings_step(&s, row_of("combat"), +1) && !settings_step(&s, row_of("combat"), -1),
          "combat cannot be switched on from the menu");
    CHECK(!settings_step(&s, row_of("cell_width"), +1), "a file-only row does not move");
    CHECK(same_settings(&s, &unchanged), "nothing changed");
    return failures;
}

static int32_t test_every_stepped_value_is_one_the_parser_takes(void) {
    int32_t failures = 0;
    Settings s = default_settings();
    bool all_taken = true;
    for (int32_t row = 0; row < settings_row_count(); row++) {
        for (int32_t press = 0; press < 2 * STEPS_EACH_WAY; press++) {
            settings_step(&s, row, press < STEPS_EACH_WAY ? +1 : -1);
            all_taken = all_taken && parser_takes(&s);
        }
    }
    CHECK(all_taken, "whatever the menu steps to can be saved and loaded without a warning");
    return failures;
}

static int32_t test_copy_row_copies_that_value_only(void) {
    int32_t failures = 0;
    Settings from = default_settings(), to = default_settings();
    CHECK(apply(&from, "fullscreen=0\ncells_per_metre=12.7\nview=side\nseed=9") == 0, "fixture");
    settings_copy_row(&to, &from, row_of("cells_per_metre"));
    CHECK(to.cells_per_metre == 12.7f, "the row's value, exactly");
    CHECK(to.fullscreen && to.view == VIEW_TOPDOWN && to.seed == 7, "the other rows stay");
    return failures;
}

/* The index of the row with this key; the count if there is none, which settings_view rejects. */
static int32_t row_of(const char *key) {
    Settings s = default_settings();
    int32_t row = 0;
    while (row < settings_row_count() && strcmp(settings_view(&s, row).key, key) != 0) {
        row++;
    }
    return row;
}

static bool parser_takes(const Settings *s) {
    Settings read_back = default_settings();
    Capture written;
    return write_settings(s, &written) && apply(&read_back, written.text) == 0 &&
           same_settings(s, &read_back);
}
