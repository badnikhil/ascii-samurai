#include "menu.h"

#include <stdio.h>

#include "hud.h"

#define MAIN_W 46
#define SETTINGS_W 66
#define PANEL_PAD_ROWS 6 /* border, blank, the items, blank, hint, blank, border */
#define MARKER_OFFSET 3  /* columns from the panel's left edge */
#define LABEL_OFFSET 5
#define VALUE_OFFSET 30 /* settings screen: the "< value >" column */
#define VALUE_W 18
#define TAG_OFFSET 50 /* settings screen: "needs restart" */
#define LABEL_CHARS (VALUE_OFFSET - LABEL_OFFSET - 1)
#define LINE_CHARS 96

static const Rgb ITEM = { 200, 205, 215 };
static const Rgb SELECTED = { 255, 225, 120 };
static const Rgb DIM = { 125, 130, 145 };
static const char *const ITEM_NAMES[MENU_ITEM_COUNT] = {
    [MENU_ITEM_RESUME] = "Resume",
    [MENU_ITEM_SETTINGS] = "Settings",
    [MENU_ITEM_QUIT] = "Quit",
};
static const char MAIN_HINT[] = "Up/Down move   Enter select   Esc resume";
static const char SETTINGS_HINT[] = "Up/Down move   Left/Right change   Esc go back";
static const char SAVE_FAILED[] = "Not saved. Changes last until you quit.";

static MenuEvent press_closed(Menu *menu, MenuKey key);
static MenuEvent press_main(Menu *menu, MenuKey key);
static MenuEvent press_settings(Menu *menu, MenuKey key, Settings *settings);
static void move_cursor(Menu *menu, MenuKey key, int32_t count);
static int32_t shown_count(const Settings *settings);
static int32_t shown_row(const Settings *settings, int32_t nth);
static HudBox centred_box(const Grid *overlay, int32_t w, int32_t items);
static void draw_main(const Menu *menu, Grid *overlay);
static void draw_settings(const Menu *menu, const Settings *settings, Grid *overlay);
static void draw_setting_row(Grid *overlay, CellPos at, SettingView view, bool selected);
static const char *tag_of(SettingMenu menu);

MenuEvent menu_press(Menu *menu, MenuKey key, Settings *settings) {
    switch (menu->screen) {
    case MENU_CLOSED: return press_closed(menu, key);
    case MENU_MAIN: return press_main(menu, key);
    case MENU_SETTINGS: return press_settings(menu, key, settings);
    }
    return MENU_EVENT_NONE;
}

void menu_draw(const Menu *menu, const Settings *settings, Grid *overlay) {
    if (!menu_is_open(menu)) {
        return;
    }
    if (menu->screen == MENU_MAIN) {
        draw_main(menu, overlay);
    } else {
        draw_settings(menu, settings, overlay);
    }
}

bool menu_has_unsaved(const Menu *menu) {
    for (int32_t row = 0; row < SETTINGS_ROWS_MAX; row++) {
        if (menu->changed.has[row]) {
            return true;
        }
    }
    return false;
}

void menu_save_done(Menu *menu, bool saved) {
    menu->save_failed = !saved;
    if (saved) {
        menu->changed = (SettingRows){ 0 };
    }
}

static MenuEvent press_closed(Menu *menu, MenuKey key) {
    if (key == MENU_KEY_BACK) {
        menu->screen = MENU_MAIN;
        menu->cursor = MENU_ITEM_RESUME;
    }
    return MENU_EVENT_NONE;
}

static MenuEvent press_main(Menu *menu, MenuKey key) {
    bool resume =
        key == MENU_KEY_BACK || (key == MENU_KEY_SELECT && menu->cursor == MENU_ITEM_RESUME);
    if (resume) {
        menu->screen = MENU_CLOSED;
    } else if (key == MENU_KEY_SELECT && menu->cursor == MENU_ITEM_SETTINGS) {
        menu->screen = MENU_SETTINGS;
        menu->cursor = 0;
    } else if (key == MENU_KEY_SELECT) {
        return MENU_EVENT_QUIT;
    } else {
        move_cursor(menu, key, MENU_ITEM_COUNT);
    }
    return MENU_EVENT_NONE;
}

static MenuEvent press_settings(Menu *menu, MenuKey key, Settings *settings) {
    if (key == MENU_KEY_BACK) {
        menu->screen = MENU_MAIN;
        menu->cursor = MENU_ITEM_SETTINGS;
        return menu_has_unsaved(menu) ? MENU_EVENT_SAVE : MENU_EVENT_NONE;
    }
    if (key == MENU_KEY_LEFT || key == MENU_KEY_RIGHT) {
        int32_t row = shown_row(settings, menu->cursor);
        if (settings_step(settings, row, key == MENU_KEY_LEFT ? -1 : +1)) {
            menu->changed.has[row] = true;
        }
    } else {
        move_cursor(menu, key, shown_count(settings));
    }
    return MENU_EVENT_NONE;
}

/* Up and down wrap; the other keys leave the cursor alone. */
static void move_cursor(Menu *menu, MenuKey key, int32_t count) {
    if (key == MENU_KEY_UP) {
        menu->cursor = (menu->cursor + count - 1) % count;
    } else if (key == MENU_KEY_DOWN) {
        menu->cursor = (menu->cursor + 1) % count;
    }
}

/* The settings screen shows every row but the file-only ones. */
static int32_t shown_count(const Settings *settings) {
    int32_t count = 0;
    for (int32_t row = 0; row < settings_row_count(); row++) {
        count += settings_view(settings, row).menu != SETTING_FILE_ONLY;
    }
    return count;
}

/* The settings row behind the nth line of the settings screen, nth < shown_count. */
static int32_t shown_row(const Settings *settings, int32_t nth) {
    int32_t row = 0;
    for (int32_t shown = 0; row < settings_row_count() - 1; row++) {
        if (settings_view(settings, row).menu != SETTING_FILE_ONLY && shown++ == nth) {
            break;
        }
    }
    return row;
}

/* In the middle, or beside the full debug panel if it would cover that and there is room.
 * A panel larger than the screen starts at its top left, so labels and values stay in sight. */
static HudBox centred_box(const Grid *overlay, int32_t w, int32_t items) {
    int32_t h = items + PANEL_PAD_ROWS;
    int32_t col = (overlay->cols - w) / 2, row = (overlay->rows - h) / 2;
    int32_t beside_hud = hud_panel_end_col(overlay);
    if (col < beside_hud && beside_hud + w <= overlay->cols) {
        col = beside_hud;
    }
    return (HudBox){ col > 0 ? col : 0, row > 0 ? row : 0, w, h };
}

static void draw_main(const Menu *menu, Grid *overlay) {
    int32_t message_rows = menu->save_failed ? 2 : 0;
    HudBox box = centred_box(overlay, MAIN_W, MENU_ITEM_COUNT + message_rows);
    hud_panel(overlay, box, "PAUSED");
    for (int32_t item = 0; item < MENU_ITEM_COUNT; item++) {
        bool selected = item == menu->cursor;
        int32_t row = box.row + 2 + item;
        grid_text(overlay, (CellPos){ box.col + MARKER_OFFSET, row }, selected ? ">" : " ",
                  SELECTED);
        grid_text(overlay, (CellPos){ box.col + LABEL_OFFSET, row }, ITEM_NAMES[item],
                  selected ? SELECTED : ITEM);
    }
    grid_text(overlay, (CellPos){ box.col + MARKER_OFFSET, box.row + box.h - 3 }, MAIN_HINT, DIM);
    if (menu->save_failed) {
        grid_text(overlay, (CellPos){ box.col + MARKER_OFFSET, box.row + 3 + MENU_ITEM_COUNT },
                  SAVE_FAILED, HUD_BAD);
    }
}

static void draw_settings(const Menu *menu, const Settings *settings, Grid *overlay) {
    int32_t count = shown_count(settings);
    HudBox box = centred_box(overlay, SETTINGS_W, count);
    hud_panel(overlay, box, "SETTINGS");
    const int32_t room = overlay->rows - box.row - 2; /* a small picture scrolls with the cursor */
    const int32_t first = menu->cursor >= room ? menu->cursor - room + 1 : 0;
    for (int32_t nth = first; nth < count; nth++) {
        CellPos at = { box.col, box.row + 2 + nth - first };
        draw_setting_row(overlay, at, settings_view(settings, shown_row(settings, nth)),
                         nth == menu->cursor);
    }
    grid_text(overlay, (CellPos){ box.col + MARKER_OFFSET, box.row + box.h - 3 }, SETTINGS_HINT,
              DIM);
}

/* "> label                    < value >     needs restart", from the panel's left edge `at` */
static void draw_setting_row(Grid *overlay, CellPos at, SettingView view, bool selected) {
    bool locked = view.menu == SETTING_LOCKED;
    Rgb colour = locked ? DIM : selected ? SELECTED : ITEM;
    char label[LINE_CHARS], value[LINE_CHARS];
    snprintf(label, sizeof label, "%.*s", LABEL_CHARS, view.label);
    snprintf(value, sizeof value, selected && !locked ? "< %-*s >" : "  %-*s  ", VALUE_W - 4,
             view.value);
    grid_text(overlay, (CellPos){ at.col + MARKER_OFFSET, at.row }, selected ? ">" : " ", SELECTED);
    grid_text(overlay, (CellPos){ at.col + LABEL_OFFSET, at.row }, label, colour);
    grid_text(overlay, (CellPos){ at.col + VALUE_OFFSET, at.row }, value, colour);
    grid_text(overlay, (CellPos){ at.col + TAG_OFFSET, at.row }, tag_of(view.menu), DIM);
}

static const char *tag_of(SettingMenu menu) {
    switch (menu) {
    case SETTING_RESTART: return "needs restart";
    case SETTING_LOCKED: return "later";
    case SETTING_LIVE:
    case SETTING_FILE_ONLY: return "";
    }
    return "";
}
