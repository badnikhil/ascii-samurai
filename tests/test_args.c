#include <stdio.h>
#include <string.h>

#include "check.h"

#include "args.h"
#include "menu.h"
#include "settings.h"

static Ui fresh_ui(void);

TEST(usage_lists_every_scene) {
    char text[4096];
    FILE *file = tmpfile();
    REQUIRE(file != NULL);
    args_usage(file);
    rewind(file);
    text[fread(text, 1, sizeof text - 1, file)] = '\0';
    fclose(file);
    for (int32_t i = 0; i < scene_count(); i++) {
        CHECK(strstr(text, scene_at(i)->summary) != NULL);
    }
}

TEST(start_argument_is_read_whole) {
    Args args = { 0 };
    Ui ui = fresh_ui();
    static const char *const REFUSED[] = {
        "",        "172",    "172:",   "0:3", "366:3", "172:24",
        "172:nan", "172:-1", "172:3x", "x:3", ":3",    "172:inf"
    };
    for (size_t i = 0; i < sizeof REFUSED / sizeof REFUSED[0]; i++) {
        CHECK(!args_parse_value(&args, &ui, "--start", REFUSED[i]));
    }
    CHECK(args_parse_value(&args, &ui, "--start", "365:23.5"));
    CHECK_INT(args.start_day, 365);
    CHECK_NEAR(args.start_hour, 23.5, 0.0);
}

TEST(rain_argument_is_read_whole_and_the_game_starts_in_that_rain) {
    Args args = { 0 };
    Ui ui = fresh_ui();
    static const char *const REFUSED[] = { "", "x", "8mm", "-1", "nan", "inf", "201" };
    for (size_t i = 0; i < sizeof REFUSED / sizeof REFUSED[0]; i++) {
        CHECK(!args_parse_value(&args, &ui, "--rain", REFUSED[i]));
        CHECK(!args.has_rain);
    }
    CHECK(args_parse_value(&args, &ui, "--rain", "0"));
    CHECK(args.has_rain);
    CHECK(args_parse_value(&args, &ui, "--rain", "8.5"));
    CHECK_NEAR(args.rain_mm_h, 8.5, 0);
}

TEST(frames_argument_is_a_whole_number_from_1) {
    Args args = { 0 };
    Ui ui = fresh_ui();
    static const char *const REFUSED[] = { "", "0", "-3", "x", "30x", "1.5", "2147483648" };
    for (size_t i = 0; i < sizeof REFUSED / sizeof REFUSED[0]; i++) {
        CHECK(!args_parse_value(&args, &ui, "--frames", REFUSED[i]));
    }
    CHECK(args_parse_value(&args, &ui, "--frames", "1"));
    CHECK_INT(args.frames, 1);
}

TEST(seed_argument_is_checked_like_the_settings_line) {
    Args args = { 0 };
    Ui ui = fresh_ui();
    CHECK(args_parse_value(&args, &ui, "--seed", "42"));
    CHECK_INT(ui.settings.seed, 42);
    CHECK(!args_parse_value(&args, &ui, "--seed", "3000000000"));
    CHECK(!args_parse_value(&args, &ui, "--seed", "x"));
    CHECK(!menu_has_unsaved(&ui.menu));
}

static Ui fresh_ui(void) {
    Ui ui = { 0 };
    settings_defaults(&ui.settings);
    return ui;
}
