/* menu: every key in every state, what the settings screen does to the settings, and the layout
 * into the overlay grid. What the app does with it: tests/test_ui.c. */
#include "check.h"

#include <stddef.h>
#include <string.h>

#include "hud.h"
#include "menu.h"
#include "settings_fixture.h"

#define OVERLAY_COLS 160 /* 1920 / 12 */
#define OVERLAY_ROWS 45  /* 1080 / 24 */
#define SMALLEST_COLS 53
#define SMALLEST_ROWS 16
#define TINY_COLS 8
#define TINY_ROWS 3

static Menu open_settings_at(const Settings *s, const char *key);
static int32_t shown_rows(const Settings *s);
static int32_t row_with(const Grid *g, const char *text, char *out_line);
static int32_t count_glyph(const Grid *g, uint8_t glyph);

TEST(closed_menu_opens_only_on_back) {
    Settings s = default_settings(), unchanged = default_settings();
    for (int32_t key = 0; key < MENU_KEY_COUNT; key++) {
        Menu menu = { 0 };
        MenuEvent event = menu_press(&menu, (MenuKey)key, &s);
        bool opens = key == MENU_KEY_BACK;
        /* only Esc opens the menu */
        CHECK(event == MENU_EVENT_NONE && menu_is_open(&menu) == opens);
    }
    Menu menu = { 0 };
    menu_press(&menu, MENU_KEY_BACK, &s);
    CHECK(menu.screen == MENU_MAIN && menu.cursor == MENU_ITEM_RESUME); /* it opens on Resume */
    CHECK(same_settings(&s, &unchanged)); /* no key on a closed menu touches the settings */
}

TEST(main_up_and_down_move_and_wrap) {
    Settings s = default_settings();
    Menu menu = { .screen = MENU_MAIN, .cursor = MENU_ITEM_RESUME };
    /* down: the next item */
    CHECK(menu_press(&menu, MENU_KEY_DOWN, &s) == MENU_EVENT_NONE &&
          menu.cursor == MENU_ITEM_SETTINGS);
    menu_press(&menu, MENU_KEY_DOWN, &s);
    menu_press(&menu, MENU_KEY_DOWN, &s);
    CHECK(menu.cursor == MENU_ITEM_RESUME); /* down past Quit: back to Resume */
    menu_press(&menu, MENU_KEY_UP, &s);
    CHECK(menu.cursor == MENU_ITEM_QUIT && menu.screen == MENU_MAIN); /* up from Resume: Quit */
}

TEST(main_left_and_right_do_nothing) {
    Settings s = default_settings(), unchanged = default_settings();
    Menu menu = { .screen = MENU_MAIN, .cursor = MENU_ITEM_SETTINGS };
    /* no event */
    CHECK(menu_press(&menu, MENU_KEY_LEFT, &s) == MENU_EVENT_NONE &&
          menu_press(&menu, MENU_KEY_RIGHT, &s) == MENU_EVENT_NONE);
    /* same screen and item */
    CHECK(menu.screen == MENU_MAIN && menu.cursor == MENU_ITEM_SETTINGS);
    CHECK(same_settings(&s, &unchanged)); /* no setting moved */
}

TEST(main_back_resumes) {
    Settings s = default_settings();
    Menu menu = { .screen = MENU_MAIN, .cursor = MENU_ITEM_QUIT };
    /* Esc on the menu resumes, whatever the cursor is on */
    CHECK(menu_press(&menu, MENU_KEY_BACK, &s) == MENU_EVENT_NONE && !menu_is_open(&menu));
}

TEST(main_select_acts_on_the_item) {
    Settings s = default_settings();
    Menu resume = { .screen = MENU_MAIN, .cursor = MENU_ITEM_RESUME };
    /* Resume closes the menu */
    CHECK(menu_press(&resume, MENU_KEY_SELECT, &s) == MENU_EVENT_NONE && !menu_is_open(&resume));
    Menu settings = { .screen = MENU_MAIN, .cursor = MENU_ITEM_SETTINGS };
    /* Settings opens the settings screen on its first row */
    CHECK(menu_press(&settings, MENU_KEY_SELECT, &s) == MENU_EVENT_NONE &&
          settings.screen == MENU_SETTINGS && settings.cursor == 0);
    Menu quit = { .screen = MENU_MAIN, .cursor = MENU_ITEM_QUIT };
    CHECK(menu_press(&quit, MENU_KEY_SELECT, &s) == MENU_EVENT_QUIT); /* Quit asks nothing */
}

TEST(settings_up_and_down_move_over_the_shown_rows) {
    Settings s = default_settings();
    Menu menu = { .screen = MENU_SETTINGS, .cursor = 0 };
    int32_t rows = shown_rows(&s);
    CHECK(rows > 0 && rows < settings_row_count()); /* file-only rows are not on the screen */
    menu_press(&menu, MENU_KEY_UP, &s);
    CHECK(menu.cursor == rows - 1); /* up from the first row: the last shown row */
    /* down from the last: the first */
    CHECK(menu_press(&menu, MENU_KEY_DOWN, &s) == MENU_EVENT_NONE && menu.cursor == 0);
    CHECK(menu.screen == MENU_SETTINGS &&
          !menu_has_unsaved(&menu)); /* moving changes nothing else */
}

TEST(settings_left_and_right_change_the_row) {
    Settings s = default_settings();
    Menu menu = open_settings_at(&s, "cells_per_metre");
    float before = s.cells_per_metre;
    CHECK_INT(menu_press(&menu, MENU_KEY_RIGHT, &s), MENU_EVENT_NONE);
    CHECK(s.cells_per_metre > before);
    CHECK(menu.changed.has[row_of("cells_per_metre")] && !menu.changed.has[row_of("seed")]);
    menu_press(&menu, MENU_KEY_LEFT, &s);
    /* left lowers it */
    menu_press(&menu, MENU_KEY_LEFT, &s);
    CHECK(s.cells_per_metre < before);
}

TEST(settings_select_changes_nothing) {
    Settings s = default_settings(), unchanged = default_settings();
    Menu menu = { .screen = MENU_SETTINGS };
    for (int32_t row = 0; row < shown_rows(&s); row++) {
        CHECK_INT(menu_press(&menu, MENU_KEY_SELECT, &s), MENU_EVENT_NONE);
        CHECK_INT(menu.cursor, row);
        menu_press(&menu, MENU_KEY_DOWN, &s);
    }
    CHECK(same_settings(&s, &unchanged) && !menu_has_unsaved(&menu));
}

TEST(settings_locked_row_does_not_change) {
    Settings s = default_settings();
    Menu menu = open_settings_at(&s, "combat");
    for (int32_t key = MENU_KEY_LEFT; key <= MENU_KEY_SELECT; key++) {
        /* combat stays off from the menu */
        CHECK(menu_press(&menu, (MenuKey)key, &s) == MENU_EVENT_NONE && !s.combat);
    }
    CHECK(!menu_has_unsaved(&menu)); /* nothing to save */
}

TEST(settings_back_saves_once_when_changed) {
    Settings s = default_settings();
    Menu menu = open_settings_at(&s, "view");
    menu_press(&menu, MENU_KEY_RIGHT, &s);
    /* leaving with a change saves */
    CHECK(menu_press(&menu, MENU_KEY_BACK, &s) == MENU_EVENT_SAVE);
    /* back on the menu, on the Settings item */
    CHECK(menu.screen == MENU_MAIN && menu.cursor == MENU_ITEM_SETTINGS);
    menu_save_done(&menu, true);
    menu_press(&menu, MENU_KEY_SELECT, &s);
    /* a second visit saves nothing */
    CHECK(menu_press(&menu, MENU_KEY_BACK, &s) == MENU_EVENT_NONE);
}

TEST(settings_back_without_a_change_does_not_save) {
    Settings s = default_settings();
    Menu menu = open_settings_at(&s, "seed");
    menu_press(&menu, MENU_KEY_DOWN, &s);
    /* the file is left alone when nothing changed */
    CHECK(menu_press(&menu, MENU_KEY_BACK, &s) == MENU_EVENT_NONE && menu.screen == MENU_MAIN);
}

TEST(failed_save_is_shown_and_tried_again) {
    Settings s = default_settings();
    Menu menu = open_settings_at(&s, "view");
    Grid overlay;
    char line[OVERLAY_COLS + 1];
    REQUIRE(grid_init(&overlay, OVERLAY_COLS, OVERLAY_ROWS));
    menu_press(&menu, MENU_KEY_RIGHT, &s);
    CHECK_INT(menu_press(&menu, MENU_KEY_BACK, &s), MENU_EVENT_SAVE);
    menu_save_done(&menu, false);
    menu_draw(&menu, &s, &overlay);
    CHECK(row_with(&overlay, "Not saved", line) > row_with(&overlay, "Quit", line));
    menu_press(&menu, MENU_KEY_SELECT, &s);
    CHECK_INT(menu_press(&menu, MENU_KEY_BACK, &s), MENU_EVENT_SAVE);
    menu_save_done(&menu, true);
    grid_clear(&overlay);
    menu_draw(&menu, &s, &overlay);
    CHECK_INT(row_with(&overlay, "Not saved", line), -1);
    grid_free(&overlay);
}

TEST(closed_menu_draws_nothing) {
    Settings s = default_settings();
    Menu menu = { 0 };
    Grid overlay;
    REQUIRE(grid_init(&overlay, OVERLAY_COLS, OVERLAY_ROWS));
    uint32_t empty = grid_hash(&overlay);
    menu_draw(&menu, &s, &overlay);
    CHECK(grid_hash(&overlay) == empty); /* the overlay is untouched */
    grid_free(&overlay);
}

TEST(open_menu_covers_only_its_panel) {
    Settings s = default_settings();
    Menu menu = { .screen = MENU_MAIN, .cursor = MENU_ITEM_RESUME };
    Grid overlay;
    REQUIRE(grid_init(&overlay, OVERLAY_COLS, OVERLAY_ROWS));
    Cell hud = cell_of('F', (Rgb){ 9, 9, 9 });
    grid_put(&overlay, (CellPos){ 0, 0 }, hud);
    grid_put(&overlay, (CellPos){ OVERLAY_COLS / 2, OVERLAY_ROWS / 2 + 2 }, hud);
    menu_draw(&menu, &s, &overlay);
    CHECK(overlay.cells[0].glyph == hud.glyph);   /* what the HUD drew beside the panel stays */
    CHECK(count_glyph(&overlay, hud.glyph) == 1); /* what it drew under the panel is covered */
    grid_free(&overlay);
}

TEST(main_layout_marks_the_cursor_item) {
    Settings s = default_settings();
    Menu menu = { .screen = MENU_MAIN, .cursor = MENU_ITEM_SETTINGS };
    Grid overlay;
    char line[OVERLAY_COLS + 1];
    REQUIRE(grid_init(&overlay, OVERLAY_COLS, OVERLAY_ROWS));
    menu_draw(&menu, &s, &overlay);
    int32_t title = row_with(&overlay, "PAUSED", line);
    int32_t resume = row_with(&overlay, "Resume", line);
    CHECK(!strstr(line, ">")); /* Resume is not marked */
    int32_t settings = row_with(&overlay, "> Settings", line);
    int32_t quit = row_with(&overlay, "Quit", line);
    /* title, then Resume, Settings (marked) and Quit on consecutive rows */
    CHECK(title >= 0 && resume > title && settings == resume + 1 && quit == settings + 1);
    /* in the middle of the screen */
    CHECK(strstr(line, "Quit") - line > OVERLAY_COLS / 3 && quit < OVERLAY_ROWS * 2 / 3 &&
          title > OVERLAY_ROWS / 4);
    grid_free(&overlay);
}

TEST(settings_layout_shows_values_and_tags) {
    Settings s = default_settings();
    Menu menu = open_settings_at(&s, "cells_per_metre");
    Grid overlay;
    char line[OVERLAY_COLS + 1];
    REQUIRE(grid_init(&overlay, OVERLAY_COLS, OVERLAY_ROWS));
    menu_draw(&menu, &s, &overlay);
    CHECK(row_with(&overlay, "SETTINGS", line) >= 0); /* the title */
    /* the row under the cursor is marked and its value sits between arrows */
    CHECK(row_with(&overlay, "> zoom ", line) >= 0 && strstr(line, "< 20 m across"));
    CHECK(!strstr(line, "needs restart")); /* a live row carries no tag */
    /* the seed row: its value, no arrows, and the restart tag */
    CHECK(row_with(&overlay, "world seed", line) >= 0 && strstr(line, " 7 ") &&
          strstr(line, "needs restart") && !strstr(line, "<"));
    /* a switch reads on */
    CHECK(row_with(&overlay, "fullscreen", line) >= 0 && strstr(line, " on "));
    CHECK(row_with(&overlay, "enemies", line) >= 0 && strstr(line, "off") && strstr(line, "later"));
    CHECK(row_with(&overlay, "screen width", line) < 0); /* file-only rows are not listed */
    grid_free(&overlay);
}

/* the panel moves aside only when there is something to cover and room beside it */
TEST(settings_panel_stands_beside_the_debug_panel) {
    static const HudStats STATS;
    static const HudInfo INFO = { .renderer = "", .gl_version = "", .view_name = "" };
    static const Cell NONE;
    Settings s = default_settings();
    Menu menu = open_settings_at(&s, "seed");
    Grid hud, overlay;
    REQUIRE(grid_init(&hud, OVERLAY_COLS, OVERLAY_ROWS));
    REQUIRE(grid_init(&overlay, OVERLAY_COLS, OVERLAY_ROWS));
    hud_draw(&hud, HUD_FULL, &STATS, &INFO);
    hud_draw(&overlay, HUD_FULL, &STATS, &INFO);
    menu_draw(&menu, &s, &overlay);
    int32_t covered = 0;
    for (int32_t i = 0; i < OVERLAY_COLS * OVERLAY_ROWS; i++) {
        covered += memcmp(&hud.cells[i], &NONE, sizeof NONE) != 0 &&
                   memcmp(&hud.cells[i], &overlay.cells[i], sizeof NONE) != 0;
    }
    CHECK_INT(covered, 0);
    char line[OVERLAY_COLS + 1];
    CHECK(row_with(&overlay, "world seed", line) >= 0 && strstr(line, "needs restart"));
    grid_free(&hud);
    grid_free(&overlay);
}

/* the widest value a row can have, and every tag, stay between the arrows and in the panel */
TEST(long_values_and_tags_fit_the_panel) {
    Settings s = default_settings();
    CHECK(apply(&s, "seed=2147483647\ncells_per_metre=3.7") == 0);
    Menu menu = open_settings_at(&s, "seed");
    Grid overlay;
    char line[OVERLAY_COLS + 1];
    REQUIRE(grid_init(&overlay, OVERLAY_COLS, OVERLAY_ROWS));
    menu_draw(&menu, &s, &overlay);
    int32_t seed = row_with(&overlay, "< 2147483647", line);
    REQUIRE(seed >= 0);
    CHECK(strstr(strstr(line, "2147483647"), " > ") && strstr(line, "needs restart"));
    ptrdiff_t arrow_col = strstr(strstr(line, "2147483647"), " > ") - line;
    int32_t right_edge = 0;
    for (int32_t col = 0; col < OVERLAY_COLS; col++) {
        if (overlay.cells[seed * OVERLAY_COLS + col].glyph == GLYPH_BOX_V) {
            right_edge = col;
        }
    }
    CHECK(strstr(line, "needs restart") + strlen("needs restart") - line < right_edge);
    menu = open_settings_at(&s, "cells_per_metre");
    grid_clear(&overlay);
    menu_draw(&menu, &s, &overlay);
    REQUIRE(row_with(&overlay, "< 86.5 m across", line) >= 0);
    CHECK_INT(strstr(strstr(line, "across"), " > ") - line, arrow_col); /* the arrows line up */
    grid_free(&overlay);
}

/* the smallest picture the settings allow, 320x200, has 53 x 16 of the small HUD cells */
TEST(panel_wider_than_the_screen_keeps_label_and_value) {
    Settings s = default_settings();
    Menu menu = open_settings_at(&s, "cells_per_metre");
    Grid overlay;
    char line[OVERLAY_COLS + 1];
    REQUIRE(grid_init(&overlay, SMALLEST_COLS, SMALLEST_ROWS));
    menu_draw(&menu, &s, &overlay);
    CHECK(row_with(&overlay, "> zoom", line) >= 0 && strstr(line, "< 20 m across"));
    menu = open_settings_at(&s, "combat");
    grid_clear(&overlay);
    menu_draw(&menu, &s, &overlay);
    CHECK(row_with(&overlay, "> enemies", line) >= 0); /* it scrolls down to the last row */
    grid_free(&overlay);
}

TEST(tiny_grid_does_not_overflow) {
    Settings s = default_settings();
    Menu main_screen = { .screen = MENU_MAIN, .cursor = MENU_ITEM_QUIT },
         settings_screen = { .screen = MENU_SETTINGS, .cursor = 0 };
    Grid overlay;
    /* every put clips: the sanitizer build is the check */
    REQUIRE(grid_init(&overlay, TINY_COLS, TINY_ROWS));
    menu_draw(&main_screen, &s, &overlay);
    menu_draw(&settings_screen, &s, &overlay);
    CHECK(overlay.cols == TINY_COLS && overlay.rows == TINY_ROWS); /* drawn into an 8x3 grid */
    grid_free(&overlay);
}

/* The settings screen with the cursor on the row of this key. */
static Menu open_settings_at(const Settings *s, const char *key) {
    Menu menu = { .screen = MENU_SETTINGS, .cursor = 0 };
    for (int32_t row = 0; row < settings_row_count(); row++) {
        SettingView view = settings_view(s, row);
        if (strcmp(view.key, key) == 0) {
            break;
        }
        menu.cursor += view.menu != SETTING_FILE_ONLY;
    }
    return menu;
}

static int32_t shown_rows(const Settings *s) {
    int32_t count = 0;
    for (int32_t row = 0; row < settings_row_count(); row++) {
        count += settings_view(s, row).menu != SETTING_FILE_ONLY;
    }
    return count;
}

/* The first overlay row whose text holds `text`, copied to out_line (OVERLAY_COLS + 1); -1 and
 * an empty line if no row does. Glyphs that are not ASCII read as spaces. */
static int32_t row_with(const Grid *g, const char *text, char *out_line) {
    for (int32_t row = 0; row < g->rows; row++) {
        for (int32_t col = 0; col < g->cols; col++) {
            uint8_t glyph = g->cells[col + row * g->cols].glyph;
            out_line[col] = glyph < GLYPH_ASCII_COUNT ? (char)(glyph + GLYPH_FIRST) : ' ';
        }
        out_line[g->cols] = 0;
        if (strstr(out_line, text)) {
            return row;
        }
    }
    out_line[0] = 0;
    return -1;
}

static int32_t count_glyph(const Grid *g, uint8_t glyph) {
    int32_t count = 0;
    for (int32_t i = 0; i < g->cols * g->rows; i++) {
        count += g->cells[i].glyph == glyph;
    }
    return count;
}
