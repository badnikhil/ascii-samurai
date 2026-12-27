#include "ui.h"

#include <stdio.h>

#define PAUSED_DIM 0.6f

static void handle_toggles(Ui *ui, const InputState *input);
static void handle_menu(Ui *ui, InputState *input, Scene *scene);
static MenuKey menu_key_of(const Ui *ui, Key key);
static void act_on_menu(Ui *ui, MenuEvent event, InputState *input);
static void save_settings(Ui *ui);

int32_t ui_frame(Ui *ui, InputState *input, Scene *scene, double elapsed_s) {
    handle_toggles(ui, input);
    handle_menu(ui, input, scene);
    if (menu_is_open(&ui->menu)) {
        /* no time passes, so the picture stays put and Resume runs no missed steps */
        return timestep_advance(&ui->clock, 0.0);
    }
    /* a step stays a step, there are only fewer in a frame: the simulation never knows */
    elapsed_s *= (double)ui_pace(ui, scene);
    return debug_pace_steps(&ui->pace, input, &ui->clock, elapsed_s);
}

float ui_pace(const Ui *ui, const Scene *scene) {
    return !ui->no_slow_time && ui->settings.blow_slow && scene_is_world_view(scene)
               ? blow_pace(&scene->blow)
               : 1;
}

bool ui_is_paused(const Ui *ui) {
    return menu_is_open(&ui->menu) || ui->pace.paused;
}

void ui_close(Ui *ui) {
    if (menu_has_unsaved(&ui->menu)) {
        save_settings(ui);
    }
}

float ui_world_dim(const Ui *ui) {
    return menu_is_open(&ui->menu) ? PAUSED_DIM : 0.0f;
}

static void handle_toggles(Ui *ui, const InputState *input) {
    if (input_frame_pressed(input, ACT_DEBUG_HUD)) {
        ui->hud = (HudMode)((ui->hud + 1) % HUD_MODE_COUNT);
    }
    if (input_frame_pressed(input, ACT_FULLSCREEN)) {
        ui->settings.fullscreen = !ui->settings.fullscreen;
    }
}

static void handle_menu(Ui *ui, InputState *input, Scene *scene) {
    bool was_open = menu_is_open(&ui->menu);
    ui->settings.view = scene->view; /* V and Z may have changed what is shown */
    ui->settings.cells_per_metre = scene->camera.cells_per_metre;
    Key key;
    for (int32_t nth = 0; (key = input_frame_key(input, nth)) != KEY_NONE; nth++) {
        MenuKey menu_key = menu_key_of(ui, key);
        if (menu_key != MENU_KEY_COUNT) {
            act_on_menu(ui, menu_press(&ui->menu, menu_key, &ui->settings), input);
        }
    }
    scene_set_display(scene, ui->settings.view, ui->settings.cells_per_metre);
    scene_set_look_ahead(scene, ui->settings.look_ahead_pct);
    scene_set_camera_breath(scene, ui->settings.camera_breath);
    sim_set_hero_pace(&scene->sim, ui->settings.hero_pace);
    scene->sim.flash.pace = ui->settings.flash;
    sim_set_rain_pct(&scene->sim, ui->settings.rain_pct);
    if (was_open && !menu_is_open(&ui->menu)) {
        input_forget_presses(input);
    }
}

/* The pause keys can be rebound; the others are fixed and count only while the menu is open. */
static MenuKey menu_key_of(const Ui *ui, Key key) {
    if (ui->settings.input.action_of_key[key] == ACT_PAUSE) {
        return MENU_KEY_BACK;
    }
    if (!menu_is_open(&ui->menu)) {
        return MENU_KEY_COUNT;
    }
    switch (key) {
    case KEY_UP:
    case KEY_W:
    case KEY_PAD_UP: return MENU_KEY_UP;
    case KEY_DOWN:
    case KEY_S:
    case KEY_PAD_DOWN: return MENU_KEY_DOWN;
    case KEY_LEFT:
    case KEY_A:
    case KEY_PAD_LEFT: return MENU_KEY_LEFT;
    case KEY_RIGHT:
    case KEY_D:
    case KEY_PAD_RIGHT: return MENU_KEY_RIGHT;
    case KEY_ENTER:
    case KEY_KP_ENTER:
    case KEY_SPACE:
    case KEY_PAD_A: return MENU_KEY_SELECT;
    case KEY_ESCAPE:
    case KEY_PAD_B: return MENU_KEY_BACK;
    default: return MENU_KEY_COUNT;
    }
}

static void act_on_menu(Ui *ui, MenuEvent event, InputState *input) {
    switch (event) {
    case MENU_EVENT_NONE: break;
    case MENU_EVENT_SAVE: save_settings(ui); break;
    case MENU_EVENT_QUIT: input_tap(input, ACT_QUIT); break;
    }
}

static void save_settings(Ui *ui) {
    bool saved = settings_save(&ui->settings, &ui->menu.changed, ui->settings_path, stderr);
    menu_save_done(&ui->menu, saved);
}
