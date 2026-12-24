/* settings: the rows as a menu sees them. What each row shows, and what one
 * press to the left or right does to its value. */
#include "check.h"

#include <string.h>

#include "settings.h"
#include "settings_fixture.h"

#define STEPS_EACH_WAY 40 /* enough to run every menu row into the end of its range */

static bool parser_takes(const Settings *s);

TEST(rows_read_in_a_players_words) {
    Settings s = default_settings();
    SettingView zoom = settings_view(&s, row_of("cells_per_metre"));
    CHECK(strcmp(zoom.label, "zoom") == 0);
    CHECK(strcmp(zoom.value, "20 m across") == 0); /* 1920 / 6 = 320 cells, 16 to the metre */
    s.cells_per_metre = 12.0f;
    CHECK(strcmp(settings_view(&s, row_of("cells_per_metre")).value, "26.7 m across") == 0);
    CHECK(strcmp(settings_view(&s, row_of("view")).value, "top-down") == 0);
    s.view = VIEW_SIDE;
    CHECK(strcmp(settings_view(&s, row_of("view")).value, "side") == 0);
    CHECK(strcmp(settings_view(&s, row_of("fullscreen")).value, "on") == 0);
    CHECK(strcmp(settings_view(&s, row_of("look_ahead")).value, "10 %") == 0);
    CHECK(strcmp(settings_view(&s, row_of("seed")).value, "7") == 0);
}

TEST(each_row_knows_its_place_in_the_menu) {
    Settings s = default_settings();
    CHECK_INT(settings_view(&s, row_of("cells_per_metre")).menu, SETTING_LIVE);
    CHECK_INT(settings_view(&s, row_of("rain")).menu, SETTING_LIVE);
    CHECK_INT(settings_view(&s, row_of("sound")).menu, SETTING_LIVE);
    CHECK_INT(settings_view(&s, row_of("volume")).menu, SETTING_LIVE);
    CHECK_INT(settings_view(&s, row_of("seed")).menu, SETTING_RESTART);
    CHECK_INT(settings_view(&s, row_of("combat")).menu, SETTING_LOCKED);
    CHECK_INT(settings_view(&s, row_of("fb_width")).menu, SETTING_FILE_ONLY);
    CHECK_INT(settings_view(&s, row_of("cell_width")).menu, SETTING_FILE_ONLY);
}

TEST(step_flips_a_switch) {
    Settings s = default_settings();
    CHECK(settings_step(&s, row_of("fullscreen"), +1) && !s.fullscreen); /* right: on to off */
    CHECK(settings_step(&s, row_of("fullscreen"), +1) && s.fullscreen);  /* right again: back on */
    CHECK(settings_step(&s, row_of("fullscreen"), -1) && !s.fullscreen); /* left flips it too */
}

TEST(step_moves_through_words_and_wraps) {
    Settings s = default_settings();
    /* right: the next word */
    CHECK(settings_step(&s, row_of("view"), +1) && s.view == VIEW_SIDE);
    CHECK(settings_step(&s, row_of("view"), +1) && s.view == VIEW_WORLD);
    /* past the last: first */
    CHECK(settings_step(&s, row_of("view"), +1) && s.view == VIEW_TOPDOWN);
    /* left of the first: last */
    CHECK(settings_step(&s, row_of("view"), -1) && s.view == VIEW_WORLD);
}

TEST(step_moves_a_number_to_the_next_multiple) {
    Settings s = default_settings();
    int32_t zoom = row_of("cells_per_metre");
    CHECK(settings_step(&s, zoom, +1) && s.cells_per_metre == 20.0f); /* 16 right: 20 */
    /* left twice: 12 */
    CHECK(settings_step(&s, zoom, -1) && settings_step(&s, zoom, -1) && s.cells_per_metre == 12.0f);
    s.cells_per_metre = 12.5f;
    CHECK(settings_step(&s, zoom, +1) && s.cells_per_metre == 16.0f); /* 12.5 right: up to 16 */
    s.cells_per_metre = 12.5f;
    CHECK(settings_step(&s, zoom, -1) && s.cells_per_metre == 12.0f); /* 12.5 left: down to 12 */
    CHECK(settings_step(&s, row_of("seed"), -1) && s.seed == 6);      /* a whole number */
}

TEST(step_stops_at_the_ends_of_the_range) {
    Settings s = default_settings();
    int32_t zoom = row_of("cells_per_metre");
    CHECK(apply(&s, "cells_per_metre=62\nseed=2147483647\n") == 0);    /* fixture */
    CHECK(settings_step(&s, zoom, +1) && s.cells_per_metre == 64.0f);  /* 62 right: the top, 64 */
    CHECK(!settings_step(&s, zoom, +1) && s.cells_per_metre == 64.0f); /* at the top: no change */
    /* 2 left: the bottom, 1, not 0 */
    CHECK(apply(&s, "cells_per_metre=2") == 0 && settings_step(&s, zoom, -1) &&
          s.cells_per_metre == 1.0f);
    /* at the bottom: no change */
    CHECK(!settings_step(&s, zoom, -1) && s.cells_per_metre == 1.0f);
    /* a whole number at its top */
    CHECK(!settings_step(&s, row_of("seed"), +1) && s.seed == (uint32_t)INT32_MAX);
    CHECK(apply(&s, "seed=0") == 0 && !settings_step(&s, row_of("seed"), -1) && s.seed == 0);
}

/* Z shows half and twice the setting, so up to 0.5 and 128 */
TEST(step_from_outside_the_range_only_goes_back_into_it) {
    Settings s = default_settings();
    int32_t zoom = row_of("cells_per_metre");
    s.cells_per_metre = 128.0f;
    CHECK(!settings_step(&s, zoom, +1) && s.cells_per_metre == 128.0f);
    CHECK(settings_step(&s, zoom, -1) && s.cells_per_metre == 64.0f);
    s.cells_per_metre = 0.5f;
    CHECK(!settings_step(&s, zoom, -1) && s.cells_per_metre == 0.5f);
    CHECK(settings_step(&s, zoom, +1) && s.cells_per_metre == 4.0f);
}

TEST(step_leaves_locked_and_file_only_rows) {
    Settings s = default_settings(), unchanged = default_settings();
    /* combat cannot be switched on from the menu */
    CHECK(!settings_step(&s, row_of("combat"), +1) && !settings_step(&s, row_of("combat"), -1));
    CHECK(!settings_step(&s, row_of("cell_width"), +1)); /* a file-only row does not move */
    CHECK(same_settings(&s, &unchanged));                /* nothing changed */
}

TEST(every_stepped_value_is_one_the_parser_takes) {
    Settings s = default_settings();
    bool all_taken = true;
    for (int32_t row = 0; row < settings_row_count(); row++) {
        for (int32_t press = 0; press < 2 * STEPS_EACH_WAY; press++) {
            settings_step(&s, row, press < STEPS_EACH_WAY ? +1 : -1);
            all_taken = all_taken && parser_takes(&s);
        }
    }
    CHECK(all_taken); /* whatever the menu steps to can be saved and loaded without a warning */
}

static bool parser_takes(const Settings *s) {
    Settings read_back = default_settings();
    Capture written;
    return write_settings(s, &written) && apply(&read_back, written.text) == 0 &&
           same_settings(s, &read_back);
}
