#include "check.h"

#include <stdio.h>

#include "settings.h"

#define EPS 1e-6

static bool write_text(const char *path, const char *text);

TEST(defaults_are_the_laptop_screen_and_the_topdown_view) {
    Settings settings;
    settings_defaults(&settings);
    CHECK_INT(settings.fb_w, 1920);
    CHECK_INT(settings.fb_h, 1080);
    CHECK_INT(settings.cell_w, 6);
    CHECK_INT(settings.cell_h, 12);
    CHECK_NEAR(settings.cells_per_metre, 16.0, EPS);
    CHECK_INT(settings.view, VIEW_TOPDOWN);
    CHECK_INT(settings.seed, 7);
    CHECK(settings.fullscreen);
    CHECK(!settings.combat);
    CHECK_INT(settings.night, NIGHT_DARK);
}

TEST(comment_and_blank_lines_are_accepted) {
    Settings settings;
    settings_defaults(&settings);
    CHECK(settings_parse_line(&settings, "# a comment\n"));
    CHECK(settings_parse_line(&settings, "\n"));
}

TEST(view_line_selects_the_side_view) {
    Settings settings;
    settings_defaults(&settings);
    CHECK(settings_parse_line(&settings, "view=side\n"));
    CHECK_INT(settings.view, VIEW_SIDE);
}

TEST(night_line_selects_readable_nights_and_refuses_other_words) {
    Settings settings;
    settings_defaults(&settings);
    CHECK(settings_parse_line(&settings, "night=readable"));
    CHECK_INT(settings.night, NIGHT_READABLE);
    CHECK(settings_parse_line(&settings, "night=dark"));
    CHECK_INT(settings.night, NIGHT_DARK);
    CHECK(!settings_parse_line(&settings, "night=pitch"));
}

TEST(combat_line_switches_the_toggle_on) {
    Settings settings;
    settings_defaults(&settings);
    CHECK(settings_parse_line(&settings, "combat=1"));
    CHECK(settings.combat);
}

TEST(cells_per_metre_line_reads_a_fraction) {
    Settings settings;
    settings_defaults(&settings);
    CHECK(settings_parse_line(&settings, "cells_per_metre=12.5"));
    CHECK_NEAR(settings.cells_per_metre, 12.5, EPS);
}

TEST(line_ending_in_spaces_and_a_carriage_return_parses) {
    Settings settings;
    settings_defaults(&settings);
    CHECK(settings_parse_line(&settings, "seed=42 \t\r\n"));
    CHECK_INT(settings.seed, 42);
}

TEST(unknown_key_is_rejected) {
    Settings settings;
    settings_defaults(&settings);
    CHECK(!settings_parse_line(&settings, "nosuchkey=1"));
}

TEST(unknown_view_is_rejected) {
    Settings settings;
    settings_defaults(&settings);
    CHECK(!settings_parse_line(&settings, "view=diagonal"));
}

TEST(line_without_equals_is_rejected) {
    Settings settings;
    settings_defaults(&settings);
    CHECK(!settings_parse_line(&settings, "junk"));
}

TEST(missing_file_keeps_the_defaults) {
    Settings settings;
    settings_defaults(&settings);
    CHECK(settings_load(&settings, test_tmp_path("does-not-exist.cfg")));
    CHECK_INT(settings.fb_w, 1920);
}

TEST(file_lines_override_the_defaults) {
    const char *path = test_tmp_path("settings.cfg");
    REQUIRE(write_text(path, "# test settings\nfb_width=640\nfb_height=360\nview=side\nseed=99\n"));
    Settings settings;
    settings_defaults(&settings);
    CHECK(settings_load(&settings, path));
    CHECK_INT(settings.fb_w, 640);
    CHECK_INT(settings.fb_h, 360);
    CHECK_INT(settings.view, VIEW_SIDE);
    CHECK_INT(settings.seed, 99);
    CHECK_INT(settings.cell_w, 6);
}

TEST(file_with_a_bad_line_fails_to_load_but_keeps_the_good_lines) {
    const char *path = test_tmp_path("bad-settings.cfg");
    REQUIRE(write_text(path, "seed=5\nnosuchkey=1\n"));
    Settings settings;
    settings_defaults(&settings);
    CHECK(!settings_load(&settings, path));
    CHECK_INT(settings.seed, 5);
}

static bool write_text(const char *path, const char *text) {
    FILE *f = fopen(path, "w");
    if (!f) {
        return false;
    }
    bool written = fputs(text, f) >= 0;
    return fclose(f) == 0 && written;
}
