/* ui: keys in at the top, as the platform feeds them; what the world, the settings file and the
 * window get out at the bottom. Frames are 60 Hz here, so a frame that runs the world is a step. */
#include "check.h"

#include <stdio.h>
#include <string.h>

#include "input_script.h"
#include "settings_fixture.h"
#include "ui.h"

#define FRAME_S (1.0001 * (double)SIM_DT_S) /* a hair over one step, so every frame runs one */
#define PAUSED_FRAMES 100
#define TAPE_STEPS 64
#define BLOW_STEPS 60 /* the draw cut, and what follows on it */
#define FILE_CHARS 512
#define OLD_FILE "# mine\nseed=7\nfullscreen=1\n"

typedef struct {
    Ui ui;
    InputState *input;
    Scene scene;
    const char *path;
} Game;

static bool game_setup(Game *fixture);
static void game_teardown(Game *fixture);
static bool new_input(Game *game);
static int32_t run(Game *game);
static int32_t frame(Game *game);
static void key_down(Game *game, Key key);
static void key_up(Game *game, Key key);
static void tap(Game *game, Key key);
static void tap_each(Game *game, const Key *keys, int32_t count);
static void open_settings(Game *game);
static bool write_text(const char *path, const char *text);
static bool file_is(const char *path, const char *text);
static bool into_the_yard(Game *game, ViewKind view);
static bool jumping(const Game *game);
static void check_select_key(Game *game, Key key, bool selects);

FIXTURE(Game, game_setup, game_teardown)

TEST_F(Game, open_menu_stops_the_world_and_resume_skips_nothing) {
    CHECK_INT(frame(fixture), 1);
    tap(fixture, KEY_ESCAPE);
    CHECK(menu_is_open(&fixture->ui.menu));
    uint32_t hash = sim_hash(&fixture->scene.sim);
    float alpha = timestep_alpha(&fixture->ui.clock);
    float camera_slip_m = fixture->scene.camera.now.slip_m.x;
    for (int32_t i = 0; i < PAUSED_FRAMES; i++) {
        CHECK_INT(frame(fixture), 0);
    }
    CHECK_INT(sim_hash(&fixture->scene.sim), hash);
    CHECK_NEAR(timestep_alpha(&fixture->ui.clock), alpha, 0.0);
    CHECK_NEAR(fixture->scene.camera.now.slip_m.x, camera_slip_m, 0.0);
    key_down(fixture, KEY_ESCAPE);
    CHECK(!menu_is_open(&fixture->ui.menu));
    CHECK_INT(frame(fixture), 1);
}

/* ] would move the clock and run a step, P would leave the world paused behind the menu */
TEST_F(Game, debug_keys_do_nothing_while_the_menu_is_open) {
    tap(fixture, KEY_ESCAPE);
    uint32_t hash = sim_hash(&fixture->scene.sim);
    tap(fixture, KEY_RBRACKET);
    tap(fixture, KEY_PERIOD);
    tap(fixture, KEY_P);
    CHECK_INT(sim_hash(&fixture->scene.sim), hash);
    key_down(fixture, KEY_ESCAPE);
    CHECK_INT(frame(fixture), 1);
    CHECK_NEAR(clock_hour(sim_clock(&fixture->scene.sim)), 6, 0.01);
}

TEST_F(Game, debug_pause_stands_still_until_p_and_steps_once_on_the_step_key) {
    tap(fixture, KEY_P);
    CHECK_INT(frame(fixture), 0);
    uint32_t step = sim_step_count(&fixture->scene.sim);
    tap(fixture, KEY_PERIOD);
    CHECK_INT(sim_step_count(&fixture->scene.sim), step + 1);
    tap(fixture, KEY_P);
    CHECK_INT(frame(fixture), 1);
}

TEST_F(Game, world_is_dimmed_only_behind_the_menu) {
    CHECK_NEAR(ui_world_dim(&fixture->ui), 0.0f, 0.0);
    tap(fixture, KEY_ESCAPE);
    CHECK(ui_world_dim(&fixture->ui) > 0.3f && ui_world_dim(&fixture->ui) < 1.0f);
}

TEST_F(Game, escape_does_not_quit_and_quit_does) {
    key_down(fixture, KEY_ESCAPE);
    CHECK(!input_frame_pressed(fixture->input, ACT_QUIT));
    tap(fixture, KEY_UP);
    key_down(fixture, KEY_ENTER);
    CHECK(input_frame_pressed(fixture->input, ACT_QUIT));
}

TEST_F(Game, enter_keypad_enter_and_space_select_whatever_jump_is_bound_to) {
    check_select_key(fixture, KEY_ENTER, true);
    check_select_key(fixture, KEY_KP_ENTER, true);
    check_select_key(fixture, KEY_SPACE, true);
    check_select_key(fixture, KEY_PAD_A, true);
    CHECK_INT(apply(&fixture->ui.settings, "key_jump=j"), 0);
    REQUIRE(new_input(fixture));
    check_select_key(fixture, KEY_SPACE, true);
    check_select_key(fixture, KEY_J, false);
}

TEST_F(Game, pause_can_be_rebound_and_escape_still_goes_back) {
    CHECK_INT(apply(&fixture->ui.settings, "key_pause=p"), 0);
    REQUIRE(new_input(fixture));
    tap(fixture, KEY_ESCAPE);
    CHECK(!menu_is_open(&fixture->ui.menu));
    tap(fixture, KEY_P);
    CHECK(menu_is_open(&fixture->ui.menu));
    tap(fixture, KEY_ESCAPE);
    CHECK(!menu_is_open(&fixture->ui.menu));
}

/* menu keys pressed while playing must not wait for the menu */
TEST_F(Game, menu_starts_on_resume_whatever_was_pressed_before) {
    static const Key BEFORE[] = { KEY_S, KEY_ENTER, KEY_DOWN, KEY_ESCAPE };
    tap_each(fixture, BEFORE, 4);
    CHECK_INT(fixture->ui.menu.screen, MENU_MAIN);
    CHECK_INT(fixture->ui.menu.cursor, MENU_ITEM_RESUME);
}

TEST_F(Game, keys_of_one_frame_act_in_their_order) {
    tap(fixture, KEY_ESCAPE);
    input_begin_frame(fixture->input);
    input_key_down(fixture->input, KEY_ENTER); /* Resume; then the world has the other key */
    input_key_down(fixture->input, KEY_DOWN);
    run(fixture);
    CHECK_INT(fixture->ui.menu.screen, MENU_CLOSED);
}

TEST_F(Game, resume_with_space_is_no_jump_but_the_next_space_is) {
    tap(fixture, KEY_ESCAPE);
    key_down(fixture, KEY_SPACE);
    CHECK(!menu_is_open(&fixture->ui.menu));
    frame(fixture);
    CHECK(!jumping(fixture));
    key_up(fixture, KEY_SPACE);
    CHECK(!jumping(fixture));
    key_down(fixture, KEY_SPACE);
    CHECK(jumping(fixture));
}

TEST_F(Game, keys_tapped_while_paused_do_nothing_later) {
    static const Key TAPPED[] = { KEY_J, KEY_K, KEY_V, KEY_Z, KEY_F, KEY_ESCAPE };
    InputScript tape;
    REQUIRE(input_script_init(&tape, TAPE_STEPS));
    tap(fixture, KEY_ESCAPE);
    input_record_to(fixture->input, &tape);
    tap_each(fixture, TAPPED, 6); /* down in one frame, up in the next; the last one resumes */
    for (int32_t i = 0; i < 4; i++) {
        frame(fixture);
    }
    REQUIRE(tape.count > 0);
    for (uint32_t step = 0; step < tape.count; step++) {
        for (int32_t action = ACT_JUMP; action <= ACT_ZOOM; action++) {
            if (action != ACT_PAUSE) {
                CHECK(!tape.steps[step].pressed[action] && !tape.steps[step].released[action]);
            }
        }
    }
    CHECK_INT(fixture->scene.view, VIEW_TOPDOWN);
    CHECK_INT(fixture->scene.zoom, 0);
    input_script_shutdown(&tape);
}

/* throw and walk held into the pause: throw let go in it, walk not */
TEST_F(Game, held_keys_go_on_after_the_pause_and_a_recording_has_one_input_per_step) {
    InputScript tape;
    REQUIRE(input_script_init(&tape, TAPE_STEPS));
    input_record_to(fixture->input, &tape);
    key_down(fixture, KEY_F);
    key_down(fixture, KEY_D);
    frame(fixture);
    tap(fixture, KEY_ESCAPE);
    key_up(fixture, KEY_F);
    uint32_t before = tape.count;
    CHECK_INT(before, sim_step_count(&fixture->scene.sim));
    key_down(fixture, KEY_SPACE);
    frame(fixture);
    CHECK_INT(tape.count, sim_step_count(&fixture->scene.sim));
    REQUIRE(tape.count > before);
    CHECK(tape.steps[before].released[ACT_THROW]);
    CHECK_NEAR(tape.steps[before].move.x, 1.0f, 0.0);
    CHECK(!tape.steps[before].pressed[ACT_JUMP]);
    input_script_shutdown(&tape);
}

TEST_F(Game, f1_and_f11_act_once_per_press_also_while_paused) {
    for (int32_t paused = 0; paused < 2; paused++) {
        HudMode hud = fixture->ui.hud;
        bool fullscreen = fixture->ui.settings.fullscreen;
        key_down(fixture, KEY_F1);
        key_down(fixture, KEY_F11);
        frame(fixture);
        frame(fixture);
        CHECK_INT(fixture->ui.hud, (hud + 1) % HUD_MODE_COUNT);
        CHECK(fixture->ui.settings.fullscreen == !fullscreen);
        key_up(fixture, KEY_F1);
        key_up(fixture, KEY_F11);
        tap(fixture, KEY_ESCAPE);
    }
}

TEST_F(Game, zoom_view_and_fullscreen_change_at_once) {
    static const Key CHANGES[] = { KEY_RIGHT, KEY_DOWN, KEY_LEFT, KEY_DOWN, KEY_RIGHT };
    open_settings(fixture);
    tap_each(fixture, CHANGES, 5);
    CHECK_NEAR(fixture->scene.camera.cells_per_metre, 20.0f, 0.0);
    CHECK(!fixture->ui.settings.fullscreen);
    CHECK_INT(fixture->scene.view, VIEW_SIDE);
}

TEST_F(Game, look_ahead_changes_at_once) {
    open_settings(fixture);
    CHECK_NEAR(fixture->scene.camera.look_ahead, 0.10f, 1e-6f);
    for (int32_t row = row_of("cells_per_metre"); row < row_of("look_ahead"); row++) {
        tap(fixture, KEY_DOWN);
    }
    tap(fixture, KEY_RIGHT);
    CHECK_NEAR(fixture->scene.camera.look_ahead, 0.15f, 1e-6f);
}

TEST_F(Game, her_speeds_change_at_once) {
    const HeroPace *pace = &fixture->scene.sim.hero.pace;
    open_settings(fixture);
    for (int32_t row = row_of("cells_per_metre"); row < row_of("walk_speed"); row++) {
        tap(fixture, KEY_DOWN);
    }
    static const Key CHANGES[] = { KEY_RIGHT, KEY_DOWN, KEY_LEFT, KEY_DOWN, KEY_RIGHT, KEY_RIGHT };
    tap_each(fixture, CHANGES, 6);
    CHECK_NEAR(pace->walk_mps, 1.5f, 1e-6f);
    CHECK_NEAR(pace->run_mps, 4.0f, 1e-6f);
    CHECK_NEAR(pace->sprint_mps, 7.0f, 1e-6f); /* and no faster */
}

TEST_F(Game, rain_setting_reaches_the_weather_at_once) {
    const Atmosphere *air = sim_atmosphere(&fixture->scene.sim);
    open_settings(fixture);
    for (int32_t row = row_of("cells_per_metre"); row < row_of("rain"); row++) {
        tap(fixture, KEY_DOWN);
    }
    CHECK_NEAR(air->config.rain_share, 1.0f, 0.0);
    tap(fixture, KEY_LEFT);
    CHECK_NEAR(air->config.rain_share, 0.75f, 0.0);
}

TEST_F(Game, menu_shows_the_view_that_v_chose) {
    tap(fixture, KEY_V);
    open_settings(fixture);
    CHECK_INT(fixture->ui.settings.view, VIEW_SIDE);
    CHECK_INT(fixture->scene.view, VIEW_SIDE);
    CHECK(!menu_has_unsaved(&fixture->ui.menu));
}

/* 16 cells per metre show 20 m; Z shows 40 m, and Right goes on from there: 12 cells, 26.7 m */
TEST_F(Game, zoom_row_shows_and_steps_from_the_picture_z_chose) {
    int32_t zoom = row_of("cells_per_metre");
    tap(fixture, KEY_Z);
    open_settings(fixture);
    CHECK(strcmp(settings_view(&fixture->ui.settings, zoom).value, "40 m across") == 0);
    CHECK_NEAR(fixture->scene.camera.cells_per_metre, 8.0f, 0.0);
    CHECK(!menu_has_unsaved(&fixture->ui.menu));
    tap(fixture, KEY_RIGHT);
    CHECK_NEAR(fixture->scene.camera.cells_per_metre, 12.0f, 0.0);
}

TEST_F(Game, opening_the_menu_leaves_the_stages_of_z_alone) {
    tap(fixture, KEY_Z);
    tap(fixture, KEY_ESCAPE);
    tap(fixture, KEY_ESCAPE);
    tap(fixture, KEY_Z);
    CHECK_NEAR(fixture->scene.camera.cells_per_metre, 32.0f, 0.0);
}

/* a blow into the post of the yard: the same steps, whatever the picture and the clock make of it
 */
TEST_F(Game, hard_blow_slows_time_and_the_simulation_never_knows) {
    uint32_t hash[3];
    int32_t frames[3];
    for (int32_t i = 0; i < 3; i++) { /* as it is; neither; and from above */
        fixture->ui.settings.blow_slow = fixture->ui.settings.blow_dim = i != 1;
        REQUIRE(into_the_yard(fixture, i == 2 ? VIEW_TOPDOWN : VIEW_WORLD));
        const uint32_t start = sim_step_count(&fixture->scene.sim);
        tap(fixture, KEY_J);
        for (frames[i] = 0; sim_step_count(&fixture->scene.sim) < start + BLOW_STEPS; frames[i]++) {
            frame(fixture);
        }
        hash[i] = sim_hash(&fixture->scene.sim);
        CHECK(fixture->scene.blow.mark_count > 0);
    }
    CHECK_INT(hash[0], hash[1]);
    CHECK_INT(hash[0], hash[2]);
    CHECK_INT(frames[1], frames[2]); /* a flat view shows none of it, so it does not wait either */
    CHECK(frames[0] > frames[1] + 6 && frames[0] < frames[1] + 20); /* 0.1 to 0.3 s */
}

TEST_F(Game, key_tapped_in_slow_time_is_not_lost) {
    REQUIRE(into_the_yard(fixture, VIEW_WORLD));
    tap(fixture, KEY_J);
    for (int32_t i = 0; i < BLOW_STEPS && fixture->scene.blow.breath_steps == 0; i++) {
        frame(fixture);
    }
    REQUIRE(fixture->scene.blow.breath_steps > 0);
    const uint32_t step = sim_step_count(&fixture->scene.sim);
    while (frame(fixture) == 0) {
    }
    input_begin_frame(fixture->input); /* down and up again within a frame without a step */
    input_key_down(fixture->input, KEY_V);
    input_key_up(fixture->input, KEY_V);
    CHECK_INT(run(fixture), 0);
    CHECK_INT(fixture->scene.view, VIEW_WORLD);
    for (int32_t i = 0; i < 4; i++) {
        frame(fixture);
    }
    CHECK(sim_step_count(&fixture->scene.sim) > step);
    CHECK(fixture->scene.view != VIEW_WORLD);
}

/* the flags of this run, and a hand edit made while it runs */
TEST_F(Game, leaving_settings_saves_what_was_changed_there_and_nothing_else) {
    CHECK_INT(apply(&fixture->ui.settings, "fullscreen=0\nseed=42"), 0);
    open_settings(fixture);
    tap(fixture, KEY_LEFT);
    CHECK(file_is(fixture->path, OLD_FILE)); /* not before the screen is left */
    REQUIRE(write_text(fixture->path, "# mine\nseed=99\nfullscreen=yes\ncells_per_metre=8\n"));
    tap(fixture, KEY_ESCAPE);
    CHECK(file_is(fixture->path, "# mine\nseed=99\nfullscreen=yes\ncells_per_metre=12\n"));
    CHECK(!menu_has_unsaved(&fixture->ui.menu));
}

TEST_F(Game, closing_the_game_on_the_settings_screen_saves) {
    open_settings(fixture);
    tap(fixture, KEY_LEFT);
    ui_close(&fixture->ui);
    Settings loaded = default_settings();
    CHECK_INT(settings_load(&loaded, fixture->path, NULL), 0);
    CHECK_NEAR(loaded.cells_per_metre, 12.0f, 0.0);
}

TEST_F(Game, closing_the_game_without_a_change_leaves_the_file_alone) {
    open_settings(fixture);
    ui_close(&fixture->ui);
    CHECK(file_is(fixture->path, OLD_FILE));
}

/* prints the reason on stderr */
TEST_F(Game, failed_save_is_told_to_the_menu) {
    fixture->ui.settings_path = "build/no-such-directory/settings.cfg";
    open_settings(fixture);
    tap(fixture, KEY_LEFT);
    tap(fixture, KEY_ESCAPE);
    CHECK(fixture->ui.menu.save_failed);
    CHECK(menu_has_unsaved(&fixture->ui.menu));
}

static bool game_setup(Game *fixture) {
    settings_defaults(&fixture->ui.settings);
    fixture->path = test_tmp_path("settings.cfg");
    fixture->ui.settings_path = fixture->path;
    const Settings *s = &fixture->ui.settings;
    SceneConfig config = { NULL, { .seed = 1 }, s->view, s->cells_per_metre };
    return new_input(fixture) && write_text(fixture->path, OLD_FILE) &&
           scene_init(&fixture->scene, &config);
}

static void game_teardown(Game *fixture) {
    input_destroy(fixture->input);
    scene_shutdown(&fixture->scene);
}

/* a fresh device side with the keys of the settings */
static bool new_input(Game *game) {
    input_destroy(game->input);
    game->input = input_create(&game->ui.settings.input);
    return game->input != NULL;
}

/* the app's part of a display frame, once its keys are in */
static int32_t run(Game *game) {
    int32_t steps = ui_frame(&game->ui, game->input, &game->scene, FRAME_S);
    scene_run_steps(&game->scene, game->input, steps);
    return steps;
}

/* a frame in which no key changes */
static int32_t frame(Game *game) {
    input_begin_frame(game->input);
    return run(game);
}

static void key_down(Game *game, Key key) {
    input_begin_frame(game->input);
    input_key_down(game->input, key);
    run(game);
}

static void key_up(Game *game, Key key) {
    input_begin_frame(game->input);
    input_key_up(game->input, key);
    run(game);
}

static void tap(Game *game, Key key) {
    key_down(game, key);
    key_up(game, key);
}

static void tap_each(Game *game, const Key *keys, int32_t count) {
    for (int32_t i = 0; i < count; i++) {
        tap(game, keys[i]);
    }
}

static void open_settings(Game *game) {
    static const Key KEYS[] = { KEY_ESCAPE, KEY_DOWN, KEY_ENTER };
    tap_each(game, KEYS, 3);
    CHECK_INT(game->ui.menu.screen, MENU_SETTINGS);
}

static bool write_text(const char *path, const char *text) {
    FILE *file = fopen(path, "w");
    if (!file) {
        return false;
    }
    bool written = fputs(text, file) >= 0;
    return fclose(file) == 0 && written;
}

static bool into_the_yard(Game *game, ViewKind view) {
    const SceneConfig config = { scene_find("slash"), { .seed = 7 }, view, 16 };
    game->ui.settings.view = view;
    scene_shutdown(&game->scene);
    if (!scene_init(&game->scene, &config)) {
        return false;
    }
    for (int32_t i = 0; i < 40; i++) {
        frame(game);
    }
    return true;
}

static bool file_is(const char *path, const char *text) {
    char bytes[FILE_CHARS];
    FILE *file = fopen(path, "r");
    size_t len = file ? fread(bytes, 1, sizeof bytes, file) : 0;
    if (file) {
        fclose(file);
    }
    return len == strlen(text) && memcmp(bytes, text, len) == 0;
}

static bool jumping(const Game *game) {
    return game->scene.sim.world.ents[game->scene.marker].vel.z > 0.0f;
}

/* from the closed menu: open it, press the key on Resume, end with it closed */
static void check_select_key(Game *game, Key key, bool selects) {
    tap(game, KEY_ESCAPE);
    tap(game, key);
    if (!CHECK(menu_is_open(&game->ui.menu) == !selects)) {
        printf("    key %d\n", key);
    }
    if (menu_is_open(&game->ui.menu)) {
        tap(game, KEY_ESCAPE);
    }
}
