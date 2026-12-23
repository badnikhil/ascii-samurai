/* menu: the pause menu. Esc opens it over the frozen world: Resume, Settings, Quit. The Settings
 * screen lists the settings rows and changes them. It is a state machine (a key in, the new state
 * and an event out) and a layout (state -> cells of the overlay grid): it never touches SDL, the
 * settings file or the simulation, so the app acts on the events and the tests drive it bare. */
#ifndef MENU_H
#define MENU_H
#include <stdbool.h>
#include <stdint.h>

#include "grid.h"
#include "settings.h"

typedef enum { MENU_CLOSED, MENU_MAIN, MENU_SETTINGS } MenuScreen;
typedef enum { MENU_ITEM_RESUME, MENU_ITEM_SETTINGS, MENU_ITEM_QUIT, MENU_ITEM_COUNT } MenuItem;
typedef enum {
    MENU_KEY_UP,
    MENU_KEY_DOWN,
    MENU_KEY_LEFT,
    MENU_KEY_RIGHT,
    MENU_KEY_SELECT,
    MENU_KEY_BACK,
    MENU_KEY_COUNT
} MenuKey;
typedef enum {
    MENU_EVENT_NONE,
    MENU_EVENT_SAVE, /* the settings screen was left with changes: write menu.changed */
    MENU_EVENT_QUIT
} MenuEvent;

typedef struct { /* all zero = closed */
    MenuScreen screen;
    int32_t cursor;      /* main screen: a MenuItem; settings screen: which of the shown rows */
    SettingRows changed; /* the settings changed here and not in the file yet */
    bool save_failed;    /* the last try to write them failed; the menu says so */
} Menu;

MenuEvent menu_press(Menu *menu, MenuKey key, Settings *settings);
bool menu_has_unsaved(const Menu *menu);
/* What came of writing menu.changed. After a failure they stay, for the next try. */
void menu_save_done(Menu *menu, bool saved);
/* The panel, in the middle of the HUD's grid and on top of what the HUD drew there. Closed:
 * nothing. The renderer dims the world behind it. */
void menu_draw(const Menu *menu, const Settings *settings, Grid *overlay);

static inline bool menu_is_open(const Menu *menu) {
    return menu->screen != MENU_CLOSED;
}

/* The sim time a display frame adds: none while the menu is open, so the world stands still and
 * resuming does not run the missed steps. */
static inline double menu_sim_elapsed_s(const Menu *menu, double elapsed_s) {
    return menu_is_open(menu) ? 0.0 : elapsed_s;
}
#endif
