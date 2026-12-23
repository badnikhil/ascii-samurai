/* menu: every key in every state, what the settings screen does to the settings, the frozen
 * sim clock while it is open, and the layout into the overlay grid. No window, no file but one
 * under build/. */
#include "selftest.h"

#include <string.h>

#include "check.h"
#include "menu.h"
#include "scene.h"
#include "settings_fixture.h"
#include "timestep.h"

#define OVERLAY_COLS 160 /* 1920 / 12 */
#define OVERLAY_ROWS 45  /* 1080 / 24 */
#define SMALLEST_COLS 53
#define SMALLEST_ROWS 16
#define TINY_COLS 8
#define TINY_ROWS 3
#define FRAME_144HZ_S (1.0 / 144.0)
#define FRAMES_PER_SECOND 144
#define SAVE_FILE "build/test-menu-settings.cfg"

static int32_t test_closed_menu_opens_only_on_back(void);
static int32_t test_main_up_and_down_move_and_wrap(void);
static int32_t test_main_left_and_right_do_nothing(void);
static int32_t test_main_back_resumes(void);
static int32_t test_main_select_acts_on_the_item(void);
static int32_t test_settings_up_and_down_move_over_the_shown_rows(void);
static int32_t test_settings_left_and_right_change_the_row(void);
static int32_t test_settings_select_steps_like_right(void);
static int32_t test_settings_locked_row_does_not_change(void);
static int32_t test_settings_back_saves_once_when_changed(void);
static int32_t test_settings_back_without_a_change_does_not_save(void);
static int32_t test_changed_settings_survive_save_and_load(void);
static int32_t test_one_run_flags_are_not_saved(void);
static int32_t test_open_menu_freezes_the_sim(void);
static int32_t test_closed_menu_draws_nothing(void);
static int32_t test_open_menu_covers_only_its_panel(void);
static int32_t test_panel_wider_than_the_screen_keeps_label_and_value(void);
static int32_t test_main_layout_marks_the_cursor_item(void);
static int32_t test_settings_layout_shows_values_and_tags(void);
static int32_t test_tiny_grid_does_not_overflow(void);

static Menu open_settings_at(const Settings *s, const char *key);
static int32_t shown_rows(const Settings *s);
static int32_t run_frames(Scene *scene, Timestep *clock, const Menu *menu, int32_t frames);
static int32_t row_with(const Grid *g, const char *text, char *out_line);
static int32_t count_glyph(const Grid *g, uint8_t glyph);

int32_t test_menu_run(void) {
    return test_closed_menu_opens_only_on_back() + test_main_up_and_down_move_and_wrap() +
           test_main_left_and_right_do_nothing() + test_main_back_resumes() +
           test_main_select_acts_on_the_item() +
           test_settings_up_and_down_move_over_the_shown_rows() +
           test_settings_left_and_right_change_the_row() + test_settings_select_steps_like_right() +
           test_settings_locked_row_does_not_change() +
           test_settings_back_saves_once_when_changed() +
           test_settings_back_without_a_change_does_not_save() +
           test_changed_settings_survive_save_and_load() + test_one_run_flags_are_not_saved() +
           test_open_menu_freezes_the_sim() + test_closed_menu_draws_nothing() +
           test_open_menu_covers_only_its_panel() +
           test_panel_wider_than_the_screen_keeps_label_and_value() +
           test_main_layout_marks_the_cursor_item() + test_settings_layout_shows_values_and_tags() +
           test_tiny_grid_does_not_overflow();
}

static int32_t test_closed_menu_opens_only_on_back(void) {
    int32_t failures = 0;
    Settings s = default_settings(), unchanged = default_settings();
    for (int32_t key = 0; key < MENU_KEY_COUNT; key++) {
        Menu menu = { 0 };
        MenuEvent event = menu_press(&menu, (MenuKey)key, &s);
        bool opens = key == MENU_KEY_BACK;
        CHECK(event == MENU_EVENT_NONE && menu_is_open(&menu) == opens, "only Esc opens the menu");
    }
    Menu menu = { 0 };
    menu_press(&menu, MENU_KEY_BACK, &s);
    CHECK(menu.screen == MENU_MAIN && menu.cursor == MENU_ITEM_RESUME, "it opens on Resume");
    CHECK(same_settings(&s, &unchanged), "no key on a closed menu touches the settings");
    return failures;
}

static int32_t test_main_up_and_down_move_and_wrap(void) {
    int32_t failures = 0;
    Settings s = default_settings();
    Menu menu = { MENU_MAIN, MENU_ITEM_RESUME, false };
    CHECK(menu_press(&menu, MENU_KEY_DOWN, &s) == MENU_EVENT_NONE &&
              menu.cursor == MENU_ITEM_SETTINGS,
          "down: the next item");
    menu_press(&menu, MENU_KEY_DOWN, &s);
    menu_press(&menu, MENU_KEY_DOWN, &s);
    CHECK(menu.cursor == MENU_ITEM_RESUME, "down past Quit: back to Resume");
    menu_press(&menu, MENU_KEY_UP, &s);
    CHECK(menu.cursor == MENU_ITEM_QUIT && menu.screen == MENU_MAIN, "up from Resume: Quit");
    return failures;
}

static int32_t test_main_left_and_right_do_nothing(void) {
    int32_t failures = 0;
    Settings s = default_settings(), unchanged = default_settings();
    Menu menu = { MENU_MAIN, MENU_ITEM_SETTINGS, false };
    CHECK(menu_press(&menu, MENU_KEY_LEFT, &s) == MENU_EVENT_NONE &&
              menu_press(&menu, MENU_KEY_RIGHT, &s) == MENU_EVENT_NONE,
          "no event");
    CHECK(menu.screen == MENU_MAIN && menu.cursor == MENU_ITEM_SETTINGS, "same screen and item");
    CHECK(same_settings(&s, &unchanged), "no setting moved");
    return failures;
}

static int32_t test_main_back_resumes(void) {
    int32_t failures = 0;
    Settings s = default_settings();
    Menu menu = { MENU_MAIN, MENU_ITEM_QUIT, false };
    CHECK(menu_press(&menu, MENU_KEY_BACK, &s) == MENU_EVENT_NONE && !menu_is_open(&menu),
          "Esc on the menu resumes, whatever the cursor is on");
    return failures;
}

static int32_t test_main_select_acts_on_the_item(void) {
    int32_t failures = 0;
    Settings s = default_settings();
    Menu resume = { MENU_MAIN, MENU_ITEM_RESUME, false };
    CHECK(menu_press(&resume, MENU_KEY_SELECT, &s) == MENU_EVENT_NONE && !menu_is_open(&resume),
          "Resume closes the menu");
    Menu settings = { MENU_MAIN, MENU_ITEM_SETTINGS, false };
    CHECK(menu_press(&settings, MENU_KEY_SELECT, &s) == MENU_EVENT_NONE &&
              settings.screen == MENU_SETTINGS && settings.cursor == 0,
          "Settings opens the settings screen on its first row");
    Menu quit = { MENU_MAIN, MENU_ITEM_QUIT, false };
    CHECK(menu_press(&quit, MENU_KEY_SELECT, &s) == MENU_EVENT_QUIT, "Quit asks nothing");
    return failures;
}

static int32_t test_settings_up_and_down_move_over_the_shown_rows(void) {
    int32_t failures = 0;
    Settings s = default_settings();
    Menu menu = { MENU_SETTINGS, 0, false };
    int32_t rows = shown_rows(&s);
    CHECK(rows > 0 && rows < settings_row_count(), "file-only rows are not on the screen");
    menu_press(&menu, MENU_KEY_UP, &s);
    CHECK(menu.cursor == rows - 1, "up from the first row: the last shown row");
    CHECK(menu_press(&menu, MENU_KEY_DOWN, &s) == MENU_EVENT_NONE && menu.cursor == 0,
          "down from the last: the first");
    CHECK(menu.screen == MENU_SETTINGS && !menu.unsaved, "moving changes nothing else");
    return failures;
}

static int32_t test_settings_left_and_right_change_the_row(void) {
    int32_t failures = 0;
    Settings s = default_settings();
    Menu menu = open_settings_at(&s, "cells_per_metre");
    float before = s.cells_per_metre;
    CHECK(menu_press(&menu, MENU_KEY_RIGHT, &s) == MENU_EVENT_CHANGED && s.cells_per_metre > before,
          "right raises the value under the cursor");
    CHECK(menu.unsaved, "and the change is waiting to be saved");
    menu_press(&menu, MENU_KEY_LEFT, &s);
    CHECK(menu_press(&menu, MENU_KEY_LEFT, &s) == MENU_EVENT_CHANGED && s.cells_per_metre < before,
          "left lowers it");
    return failures;
}

static int32_t test_settings_select_steps_like_right(void) {
    int32_t failures = 0;
    Settings s = default_settings();
    Menu menu = open_settings_at(&s, "fullscreen");
    CHECK(menu_press(&menu, MENU_KEY_SELECT, &s) == MENU_EVENT_CHANGED && !s.fullscreen,
          "Enter flips the switch under the cursor");
    return failures;
}

static int32_t test_settings_locked_row_does_not_change(void) {
    int32_t failures = 0;
    Settings s = default_settings();
    Menu menu = open_settings_at(&s, "combat");
    for (int32_t key = MENU_KEY_LEFT; key <= MENU_KEY_SELECT; key++) {
        CHECK(menu_press(&menu, (MenuKey)key, &s) == MENU_EVENT_NONE && !s.combat,
              "combat stays off from the menu");
    }
    CHECK(!menu.unsaved, "nothing to save");
    return failures;
}

static int32_t test_settings_back_saves_once_when_changed(void) {
    int32_t failures = 0;
    Settings s = default_settings();
    Menu menu = open_settings_at(&s, "view");
    menu_press(&menu, MENU_KEY_RIGHT, &s);
    CHECK(menu_press(&menu, MENU_KEY_BACK, &s) == MENU_EVENT_SAVE, "leaving with a change saves");
    CHECK(menu.screen == MENU_MAIN && menu.cursor == MENU_ITEM_SETTINGS && !menu.unsaved,
          "back on the menu, on the Settings item");
    menu_press(&menu, MENU_KEY_SELECT, &s);
    CHECK(menu_press(&menu, MENU_KEY_BACK, &s) == MENU_EVENT_NONE, "a second visit saves nothing");
    return failures;
}

static int32_t test_settings_back_without_a_change_does_not_save(void) {
    int32_t failures = 0;
    Settings s = default_settings();
    Menu menu = open_settings_at(&s, "seed");
    menu_press(&menu, MENU_KEY_DOWN, &s);
    CHECK(menu_press(&menu, MENU_KEY_BACK, &s) == MENU_EVENT_NONE && menu.screen == MENU_MAIN,
          "the file is left alone when nothing changed");
    return failures;
}

static int32_t test_changed_settings_survive_save_and_load(void) {
    int32_t failures = 0;
    Settings s = default_settings(), loaded = default_settings();
    Menu menu = open_settings_at(&s, "cells_per_metre");
    menu_press(&menu, MENU_KEY_LEFT, &s);
    menu = open_settings_at(&s, "fullscreen");
    menu_press(&menu, MENU_KEY_RIGHT, &s);
    menu.unsaved = true;
    CHECK(menu_press(&menu, MENU_KEY_BACK, &s) == MENU_EVENT_SAVE &&
              settings_save(&s, SAVE_FILE, NULL),
          "the app's part: save on the event");
    CHECK(settings_load(&loaded, SAVE_FILE, NULL) == 0 && same_settings(&s, &loaded),
          "a restart reads the same settings back");
    CHECK(loaded.cells_per_metre == 12.0f && !loaded.fullscreen, "zoom 12, windowed");
    remove(SAVE_FILE);
    return failures;
}

/* two copies, as the app keeps them: the run's settings, and the file's, which take only the row
 * the menu changed */
static int32_t test_one_run_flags_are_not_saved(void) {
    int32_t failures = 0;
    Settings saved = default_settings(), run = saved, loaded = default_settings();
    CHECK(apply(&run, "fullscreen=0\nview=side\nseed=99") == 0, "fixture: --windowed and so on");
    Menu menu = open_settings_at(&run, "cells_per_metre");
    CHECK(menu_press(&menu, MENU_KEY_RIGHT, &run) == MENU_EVENT_CHANGED, "one change in the menu");
    settings_copy_row(&saved, &run, menu_settings_row(&menu, &run));
    CHECK(settings_save(&saved, SAVE_FILE, NULL) && settings_load(&loaded, SAVE_FILE, NULL) == 0,
          "saved and read back");
    CHECK(loaded.cells_per_metre == run.cells_per_metre, "the change is in the file");
    CHECK(loaded.fullscreen && loaded.view == VIEW_TOPDOWN && loaded.seed == 7,
          "the flags of this run are not");
    remove(SAVE_FILE);
    return failures;
}

static int32_t test_open_menu_freezes_the_sim(void) {
    int32_t failures = 0;
    Settings s = default_settings();
    Scene scene;
    scene_init(&scene, s.seed, s.view, s.cells_per_metre);
    Timestep clock = { 0 };
    Menu menu = { 0 };
    CHECK(run_frames(&scene, &clock, &menu, FRAMES_PER_SECOND) > 0, "closed: the sim runs");
    uint32_t step_at_pause = scene.world.step;
    float alpha_at_pause = timestep_alpha(&clock);
    menu_press(&menu, MENU_KEY_BACK, &s);
    CHECK(run_frames(&scene, &clock, &menu, 10 * FRAMES_PER_SECOND) == 0 &&
              scene.world.step == step_at_pause,
          "open for ten seconds: not one sim step");
    CHECK(timestep_alpha(&clock) == alpha_at_pause, "and the picture stays where it was");
    menu_press(&menu, MENU_KEY_BACK, &s);
    CHECK(run_frames(&scene, &clock, &menu, 1) <= 1, "resuming does not run the missed steps");
    CHECK(run_frames(&scene, &clock, &menu, FRAMES_PER_SECOND) > 0, "and the sim runs again");
    return failures;
}

static int32_t test_closed_menu_draws_nothing(void) {
    int32_t failures = 0;
    Settings s = default_settings();
    Menu menu = { 0 };
    Grid overlay;
    if (!grid_init(&overlay, OVERLAY_COLS, OVERLAY_ROWS)) {
        CHECK(false, "grid_init");
        return failures;
    }
    uint32_t empty = grid_hash(&overlay);
    menu_draw(&menu, &s, &overlay);
    CHECK(grid_hash(&overlay) == empty, "the overlay is untouched");
    grid_free(&overlay);
    return failures;
}

static int32_t test_open_menu_covers_only_its_panel(void) {
    int32_t failures = 0;
    Settings s = default_settings();
    Menu menu = { MENU_MAIN, MENU_ITEM_RESUME, false };
    Grid overlay;
    if (!grid_init(&overlay, OVERLAY_COLS, OVERLAY_ROWS)) {
        CHECK(false, "grid_init");
        return failures;
    }
    Cell hud = cell_of('F', (Rgb){ 9, 9, 9 });
    grid_put(&overlay, (CellPos){ 0, 0 }, hud);
    grid_put(&overlay, (CellPos){ OVERLAY_COLS / 2, OVERLAY_ROWS / 2 + 2 }, hud);
    menu_draw(&menu, &s, &overlay);
    CHECK(overlay.cells[0].glyph == hud.glyph, "what the HUD drew beside the panel stays");
    CHECK(count_glyph(&overlay, hud.glyph) == 1, "what it drew under the panel is covered");
    grid_free(&overlay);
    return failures;
}

static int32_t test_main_layout_marks_the_cursor_item(void) {
    int32_t failures = 0;
    Settings s = default_settings();
    Menu menu = { MENU_MAIN, MENU_ITEM_SETTINGS, false };
    Grid overlay;
    char line[OVERLAY_COLS + 1];
    if (!grid_init(&overlay, OVERLAY_COLS, OVERLAY_ROWS)) {
        CHECK(false, "grid_init");
        return failures;
    }
    menu_draw(&menu, &s, &overlay);
    int32_t title = row_with(&overlay, "PAUSED", line);
    int32_t resume = row_with(&overlay, "Resume", line);
    CHECK(!strstr(line, ">"), "Resume is not marked");
    int32_t settings = row_with(&overlay, "> Settings", line);
    int32_t quit = row_with(&overlay, "Quit", line);
    CHECK(title >= 0 && resume > title && settings == resume + 1 && quit == settings + 1,
          "title, then Resume, Settings (marked) and Quit on consecutive rows");
    CHECK(strstr(line, "Quit") - line > OVERLAY_COLS / 3 && quit < OVERLAY_ROWS * 2 / 3 &&
              title > OVERLAY_ROWS / 4,
          "in the middle of the screen");
    grid_free(&overlay);
    return failures;
}

static int32_t test_settings_layout_shows_values_and_tags(void) {
    int32_t failures = 0;
    Settings s = default_settings();
    Menu menu = open_settings_at(&s, "cells_per_metre");
    Grid overlay;
    char line[OVERLAY_COLS + 1];
    if (!grid_init(&overlay, OVERLAY_COLS, OVERLAY_ROWS)) {
        CHECK(false, "grid_init");
        return failures;
    }
    menu_draw(&menu, &s, &overlay);
    CHECK(row_with(&overlay, "SETTINGS", line) >= 0, "the title");
    CHECK(row_with(&overlay, "> zoom, cells per metre", line) >= 0 && strstr(line, "< 16"),
          "the row under the cursor is marked and its value sits between arrows");
    CHECK(!strstr(line, "needs restart"), "a live row carries no tag");
    CHECK(row_with(&overlay, "world seed", line) >= 0 && strstr(line, " 7 ") &&
              strstr(line, "needs restart") && !strstr(line, "<"),
          "the seed row: its value, no arrows, and the restart tag");
    CHECK(row_with(&overlay, "fullscreen", line) >= 0 && strstr(line, " on "), "a switch reads on");
    CHECK(row_with(&overlay, "combat", line) >= 0 && strstr(line, "off") && strstr(line, "not yet"),
          "combat: off, not yet");
    CHECK(row_with(&overlay, "world cell", line) < 0, "file-only rows are not listed");
    grid_free(&overlay);
    return failures;
}

/* the smallest picture the settings allow, 320x200, has 53 x 16 of the small HUD cells */
static int32_t test_panel_wider_than_the_screen_keeps_label_and_value(void) {
    int32_t failures = 0;
    Settings s = default_settings();
    Menu menu = open_settings_at(&s, "fb_width");
    Grid overlay;
    char line[OVERLAY_COLS + 1];
    if (!grid_init(&overlay, SMALLEST_COLS, SMALLEST_ROWS)) {
        CHECK(false, "grid_init");
        return failures;
    }
    menu_draw(&menu, &s, &overlay);
    CHECK(row_with(&overlay, "> framebuffer width", line) >= 0 && strstr(line, "< 1920"),
          "a width set too small can still be read and changed back");
    CHECK(row_with(&overlay, "combat", line) >= 0, "down to the last row");
    grid_free(&overlay);
    return failures;
}

static int32_t test_tiny_grid_does_not_overflow(void) {
    int32_t failures = 0;
    Settings s = default_settings();
    Menu main_screen = { MENU_MAIN, MENU_ITEM_QUIT, false },
         settings_screen = { MENU_SETTINGS, 0, false };
    Grid overlay;
    if (!grid_init(&overlay, TINY_COLS, TINY_ROWS)) {
        CHECK(false, "grid_init");
        return failures;
    }
    menu_draw(&main_screen, &s, &overlay); /* every put clips: the sanitizer build is the check */
    menu_draw(&settings_screen, &s, &overlay);
    CHECK(overlay.cols == TINY_COLS && overlay.rows == TINY_ROWS, "drawn into an 8x3 grid");
    grid_free(&overlay);
    return failures;
}

/* The settings screen with the cursor on the row of this key. */
static Menu open_settings_at(const Settings *s, const char *key) {
    Menu menu = { MENU_SETTINGS, 0, false };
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

/* The frame loop's sim part at 144 Hz; returns the sim steps it ran. */
static int32_t run_frames(Scene *scene, Timestep *clock, const Menu *menu, int32_t frames) {
    int32_t total = 0;
    for (int32_t frame = 0; frame < frames; frame++) {
        int32_t steps = timestep_advance(clock, menu_sim_elapsed_s(menu, FRAME_144HZ_S));
        for (int32_t i = 0; i < steps; i++) {
            scene_step(scene);
        }
        total += steps;
    }
    return total;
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
