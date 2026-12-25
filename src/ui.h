/* ui: what the player's keys do outside the simulation, once per display frame. F1 and F11, the
 * pause menu over the frozen world, the settings changed in it, and how many steps the simulation
 * gets. The app draws what is in here; nothing here touches SDL. */
#ifndef UI_H
#define UI_H
#include <stdbool.h>
#include <stdint.h>

#include "debug_pace.h"
#include "hud.h"
#include "input.h"
#include "menu.h"
#include "scene.h"
#include "settings.h"
#include "timestep.h"

typedef struct {
    Settings settings;         /* what this run uses, and what the menu shows */
    const char *settings_path; /* borrowed: where the menu saves */
    HudMode hud;
    Menu menu;
    Timestep clock;
    DebugPace pace;
    bool no_slow_time; /* for this run, whatever the setting says */
} Ui;

/* After the platform fed this frame's keys: acts on them and returns the simulation steps to run
 * now, none while the menu is open. Quit in the menu is a press of ACT_QUIT. */
int32_t ui_frame(Ui *ui, InputState *input, Scene *scene, double elapsed_s);
float ui_pace(const Ui *ui, const Scene *scene); /* game seconds per second, by a hard blow */
bool ui_is_paused(const Ui *ui);                 /* by the menu or the debug key */
void ui_close(Ui *ui);            /* saves what the menu changed and has not saved yet */
float ui_world_dim(const Ui *ui); /* 0..1: how much darker the world is drawn */
#endif
