/* The debug keys through the game's own path: key events, the pace gate, the step loop. */
#include "check.h"

#include <string.h>

#include "debug_pace.h"
#include "input_script.h"
#include "moon.h"
#include "scene.h"
#include "sun.h"

#define FRAME_S (1.0 / SIM_HZ)
#define STEPS_PER_HOUR 3600 /* at the default time scale, one calendar second per step */
#define PAUSED_FRAMES 5
#define SLOW_FRAMES 600
#define REPLAY_CAPACITY 64
#define TILT_DEG 23.44 /* of the Earth's axis */
#define LATITUDE_DEG 35.0
#define HILL_TOP_X_M 64.0
#define HILL_TOP_Y_M 64.0
#define HILL_HEIGHT_M 2.5
#define HILL_BUMP_M 1.0f

typedef struct { /* the window loop without a window */
    InputState *input;
    Scene scene;
    DebugPace pace;
    Timestep timestep;
} Game;

static void raise_a_hill(Sim *sim);
static void raise_a_bump(Sim *sim, int32_t key);

/* places of its own and the first and last of the four keys, so that mixed-up indices show */
static const SceneDef TWO_KEY_SCENE = {
    .name = "two keys",
    .setup = raise_a_hill,
    .places = { { "a", { 10, 20 } },
                { "b", { 30, 45 } },
                { "c", { 60, 15 } },
                { "d", { 90, 80 } } },
    .on_key = raise_a_bump,
    .key_names = { "bump at 11", NULL, NULL, "bump at 14" },
};

static bool game_setup(Game *fixture);
static void game_teardown(Game *fixture);
static bool game_open(Game *game, const SceneDef *def, bool with_debug_keys);
static int32_t frame(Game *game);
static int32_t tap(Game *game, Key key);
static void one_frame_of(Game *game, double elapsed_s);
static void press_quickly(Game *game, Key key, int32_t presses, int32_t display_hz);
static Vec3 marker_pos(const Game *game);
static void check_clock(const Game *game, int32_t day_of_year, double day_s);
static double degrees(double radians);

FIXTURE(Game, game_setup, game_teardown)

TEST_F(Game, pause_holds_the_step_count_until_it_is_pressed_again) {
    frame(fixture);
    uint32_t before = sim_step_count(&fixture->scene.sim);
    CHECK(before > 0);
    tap(fixture, KEY_P);
    for (int32_t i = 0; i < PAUSED_FRAMES; i++) {
        CHECK_INT(frame(fixture), 0);
    }
    CHECK_INT(sim_step_count(&fixture->scene.sim), before);
    tap(fixture, KEY_P);
    CHECK(sim_step_count(&fixture->scene.sim) > before);
}

TEST_F(Game, step_key_advances_one_step_per_press_while_paused) {
    tap(fixture, KEY_P);
    uint32_t before = sim_step_count(&fixture->scene.sim);
    for (uint32_t press = 1; press <= 3; press++) {
        CHECK_INT(tap(fixture, KEY_PERIOD), 1);
        CHECK_INT(sim_step_count(&fixture->scene.sim), before + press);
    }
}

/* the release of one press must not stand in front of the next press */
TEST_F(Game, every_hour_press_counts_while_paused) {
    tap(fixture, KEY_P);
    double before_s = fixture->scene.sim.clock.day_s;
    for (int32_t press = 0; press < 3; press++) {
        CHECK_INT(tap(fixture, KEY_RBRACKET), 1);
    }
    check_clock(fixture, CLOCK_START_DAY_OF_YEAR, before_s + 3 * CLOCK_HOUR_S + 3);
}

/* down and up inside one display frame; the key must not stay held */
TEST_F(Game, flicked_hour_key_counts_once_while_paused) {
    tap(fixture, KEY_P);
    double before_s = fixture->scene.sim.clock.day_s;
    for (int32_t press = 0; press < 2; press++) {
        input_key_down(fixture->input, KEY_RBRACKET);
        input_key_up(fixture->input, KEY_RBRACKET);
        frame(fixture);
        frame(fixture);
    }
    check_clock(fixture, CLOCK_START_DAY_OF_YEAR, before_s + 2 * CLOCK_HOUR_S + 2);
    Input next;
    input_take_step(fixture->input, SIM_DT_S, &next);
    CHECK(!next.held[ACT_DEBUG_HOUR_FORWARD]);
}

TEST_F(Game, jump_tapped_during_a_pause_does_nothing_after_it) {
    frame(fixture);
    frame(fixture); /* she stands */
    tap(fixture, KEY_P);
    tap(fixture, KEY_SPACE);
    tap(fixture, KEY_P);
    CHECK_NEAR(fixture->scene.sim.world.ents[fixture->scene.marker].vel.z, 0.0, 0.0);
}

TEST_F(Game, slow_motion_key_in_a_pause_runs_no_step) {
    tap(fixture, KEY_P);
    CHECK_INT(tap(fixture, KEY_COMMA), 0);
}

TEST(pace_has_a_name_for_each_state) {
    CHECK(!strcmp(debug_pace_name(&(DebugPace){ false, false }), "running"));
    CHECK(!strcmp(debug_pace_name(&(DebugPace){ false, true }), "slow motion"));
    CHECK(!strcmp(debug_pace_name(&(DebugPace){ true, true }), "PAUSED"));
}

/* 5 presses a second, on a slow and a fast display: slow motion takes 6 steps in that second, and
 * the queue for them holds two taps */
TEST(quick_presses_in_slow_motion_all_count) {
    const int32_t display_hz[] = { 30, 60, 144 };
    for (int32_t k = 0; k < 3; k++) {
        Game game = { 0 };
        if (CHECK(game_open(&game, scene_find("core"), true))) {
            game.pace.slow = true;
            press_quickly(&game, KEY_RBRACKET, 6, display_hz[k]);
            CHECK_NEAR(clock_hour(sim_clock(&game.scene.sim)), 12, 0.01);
            press_quickly(&game, KEY_EQUALS, 14, display_hz[k]);
            CHECK_INT(sim_clock(&game.scene.sim)->day_of_year, CLOCK_START_DAY_OF_YEAR + 14);
        }
        game_teardown(&game);
    }
}

TEST_F(Game, hour_key_right_before_a_pause_in_slow_motion_counts) {
    fixture->pace.slow = true;
    input_key_down(fixture->input, KEY_RBRACKET);
    one_frame_of(fixture, 1.0 / 144);
    input_key_up(fixture->input, KEY_RBRACKET);
    input_key_down(fixture->input, KEY_P);
    one_frame_of(fixture, 1.0 / 144);
    CHECK(fixture->pace.paused);
    CHECK_NEAR(clock_hour(sim_clock(&fixture->scene.sim)), 7, 0.01);
}

TEST_F(Game, slow_motion_runs_a_tenth_of_the_steps) {
    tap(fixture, KEY_COMMA);
    int32_t steps = 0;
    for (int32_t i = 0; i < SLOW_FRAMES; i++) {
        steps += debug_pace_steps(&fixture->pace, fixture->input, &fixture->timestep, FRAME_S);
    }
    CHECK_NEAR(steps, SLOW_FRAMES / 10, 1);
}

/* each tap also runs two steps of one calendar second */
TEST_F(Game, hour_keys_move_the_clock_an_hour_across_midnight) {
    for (int32_t i = 0; i < 7; i++) {
        tap(fixture, KEY_LBRACKET);
    }
    check_clock(fixture, CLOCK_START_DAY_OF_YEAR - 1, CLOCK_DAY_S - CLOCK_HOUR_S + 14);
    tap(fixture, KEY_RBRACKET);
    check_clock(fixture, CLOCK_START_DAY_OF_YEAR, 16);
}

TEST_F(Game, rain_key_goes_from_dry_to_a_downpour_and_back) {
    const Atmosphere *air = &fixture->scene.sim.atmosphere;
    static const float RATES[] = { 1, 4, 20 };
    for (size_t i = 0; i < sizeof RATES / sizeof RATES[0]; i++) {
        tap(fixture, KEY_R);
        CHECK_NEAR(air->held_rain_mm_h, RATES[i], 0);
        CHECK(air->is_held);
        CHECK(air->rain_rate_mm_h < RATES[i]); /* it takes 20 s */
        for (int32_t k = 0; k < 25 * SIM_HZ; k++) {
            frame(fixture);
        }
        CHECK_REL(air->rain_rate_mm_h, RATES[i], 0.1);
    }
    tap(fixture, KEY_R);
    CHECK_NEAR(air->held_rain_mm_h, 0, 0);
    CHECK(air->is_held); /* a scene without weather is clear again */
    CHECK_INT(air->regime, REGIME_CLEAR);
}

TEST(rain_key_calms_a_wind_that_is_held_until_the_rain_is_over) {
    Game game = { 0 };
    if (CHECK(game_open(&game, scene_find("meadow"), true))) {
        const WindField *wind = &game.scene.sim.wind;
        const Vec2 dry_mps = wind->mean_mps;
        tap(&game, KEY_R);
        CHECK_NEAR(vec2_len(wind->mean_mps), 3, 0.01);
        for (int32_t i = 0; i < 3; i++) {
            tap(&game, KEY_R);
        }
        CHECK_NEAR(wind->mean_mps.x, dry_mps.x, 0);
        CHECK_NEAR(wind->mean_mps.y, dry_mps.y, 0);
    }
    game_teardown(&game);
}

TEST_F(Game, day_keys_move_the_date_a_day) {
    tap(fixture, KEY_EQUALS);
    tap(fixture, KEY_EQUALS);
    check_clock(fixture, CLOCK_START_DAY_OF_YEAR + 2, CLOCK_START_DAY_S + 4);
    tap(fixture, KEY_MINUS);
    check_clock(fixture, CLOCK_START_DAY_OF_YEAR + 1, CLOCK_START_DAY_S + 6);
}

/* noon at the June solstice: 90 - latitude + the tilt of the axis */
TEST_F(Game, six_hours_on_from_the_start_the_sun_stands_at_its_highest) {
    for (int32_t i = 0; i < 6; i++) {
        tap(fixture, KEY_RBRACKET);
    }
    const SimClock *clock = sim_clock(&fixture->scene.sim);
    double altitude_rad = sun_altitude_rad(clock->day_of_year, clock->day_s, SITE_LATITUDE_RAD);
    CHECK_NEAR(degrees(altitude_rad), 90 - LATITUDE_DEG + TILT_DEG, 0.05);
}

TEST_F(Game, hour_key_puts_the_moon_where_an_hour_of_waiting_puts_it) {
    Input nothing = input_neutral();
    SimClock waited = *sim_clock(&fixture->scene.sim);
    Vec3 before = moon_direction(clock_calendar_day(&waited), SITE_LATITUDE_RAD);
    for (int32_t i = 0; i < STEPS_PER_HOUR; i++) {
        clock_step(&waited);
    }
    nothing.pressed[ACT_DEBUG_HOUR_FORWARD] = true;
    fixture->scene.sim.clock.time_scale = 0; /* the jump alone */
    scene_step(&fixture->scene, &nothing);
    Vec3 there = moon_direction(clock_calendar_day(&waited), SITE_LATITUDE_RAD);
    Vec3 jumped =
        moon_direction(clock_calendar_day(sim_clock(&fixture->scene.sim)), SITE_LATITUDE_RAD);
    CHECK_NEAR(jumped.x, there.x, 1e-6);
    CHECK_NEAR(jumped.y, there.y, 1e-6);
    CHECK_NEAR(jumped.z, there.z, 1e-6);
    CHECK(there.z - before.z > 0.1f); /* new moon: it climbs with the morning sun */
}

TEST_F(Game, time_scale_key_goes_from_60_to_600_to_1_and_back) {
    const float expected[] = { 600, 1, 60 };
    for (int32_t i = 0; i < 3; i++) {
        tap(fixture, KEY_T);
        CHECK_NEAR(sim_clock(&fixture->scene.sim)->time_scale, expected[i], 0.0);
    }
}

/* from the middle of a jump: she arrives at rest */
TEST_F(Game, place_key_puts_the_hero_and_the_camera_on_the_hill_top) {
    frame(fixture);
    tap(fixture, KEY_SPACE);
    input_key_down(fixture->input, KEY_F6);
    frame(fixture);
    CHECK_NEAR(marker_pos(fixture).x, HILL_TOP_X_M, 1e-4);
    CHECK_NEAR(marker_pos(fixture).y, HILL_TOP_Y_M, 1e-4);
    CHECK_NEAR(marker_pos(fixture).z, HILL_HEIGHT_M, 1e-3);
    /* nor drawn on the way up from below the ground */
    CHECK_NEAR(fixture->scene.sim.world.ents[fixture->scene.marker].prev.z, HILL_HEIGHT_M, 1e-3);
    CHECK_NEAR(fixture->scene.camera.now.ground_m, HILL_HEIGHT_M, 0.05);
}

TEST(each_place_key_goes_to_its_own_place_of_the_scene) {
    const Key keys[SCENE_PLACES] = { KEY_F5, KEY_F6, KEY_F7, KEY_F8 };
    Game game = { 0 };
    if (CHECK(game_open(&game, &TWO_KEY_SCENE, true))) {
        CHECK_NEAR(marker_pos(&game).x, 10.0, 0.0); /* the start is the first place */
        for (int32_t i = SCENE_PLACES - 1; i >= 0; i--) {
            tap(&game, keys[i]);
            CHECK_NEAR(marker_pos(&game).x, TWO_KEY_SCENE.places[i].at_m.x, 0.0);
            CHECK_NEAR(marker_pos(&game).y, TWO_KEY_SCENE.places[i].at_m.y, 0.0);
        }
    }
    game_teardown(&game);
}

/* the step after the key starts from the new place: the first step of a walk is on top */
TEST_F(Game, place_key_acts_before_its_step) {
    Input in = input_neutral();
    in.move = (Vec2){ 1, 0 };
    in.pressed[ACT_DEBUG_PLACE_2] = true;
    scene_step(&fixture->scene, &in);
    CHECK_NEAR(marker_pos(fixture).x, HILL_TOP_X_M + 0.0871 / SIM_HZ, 1e-4);
    CHECK(marker_pos(fixture).x > (float)HILL_TOP_X_M);
}

TEST(place_without_a_name_is_no_place) {
    Game game = { 0 };
    if (CHECK(game_open(&game, scene_find("flat"), true))) {
        tap(&game, KEY_F8);
        CHECK_NEAR(marker_pos(&game).x, 48.0, 0.0);
        CHECK_NEAR(marker_pos(&game).y, 64.0, 0.0);
    }
    game_teardown(&game);
}

/* the light and the eye go along: no half minute of getting used to the dark */
TEST_F(Game, hour_keys_bring_the_night_with_eyes_used_to_it) {
    for (int32_t i = 0; i < 6; i++) {
        tap(fixture, KEY_LBRACKET);
    }
    const Scene *scene = &fixture->scene;
    CHECK(sky_light_ground_lux(sim_sky(&scene->sim)) < 0.01f);
    const Eye used_to_it = eye_used_to(sim_sky(&scene->sim));
    const GlrGrade there = scene_grade(scene, NIGHT_DARK);
    const GlrGrade wanted = eye_grade(&used_to_it, sim_sky(&scene->sim), NIGHT_DARK, scene->view);
    CHECK_REL(rgbf_luminance(there.light), rgbf_luminance(wanted.light), 0.02);
}

/* the same for a scene's own keys: to midnight, and back to dusk without a flash */
TEST(scene_keys_that_choose_an_hour_take_the_eyes_along) {
    Game game = { 0 };
    if (CHECK(game_open(&game, scene_find("sky"), true))) {
        const Key keys[] = { KEY_2, KEY_1 };
        for (int32_t i = 0; i < 2; i++) {
            tap(&game, keys[i]);
            const float used_to = eye_used_to(sim_sky(&game.scene.sim)).adapted_ln_lux;
            CHECK_NEAR(game.scene.eye.adapted_ln_lux, used_to, 0.05);
        }
    }
    game_teardown(&game);
}

TEST(scene_keys_reach_the_scene_and_an_unnamed_one_does_nothing) {
    Game game = { 0 };
    if (CHECK(game_open(&game, &TWO_KEY_SCENE, true))) {
        const Terrain *terrain = &game.scene.sim.terrain;
        tap(&game, KEY_2);
        tap(&game, KEY_3);
        CHECK_NEAR(terrain_height(terrain, 11, 60), 0.0, 1e-6);
        CHECK_NEAR(terrain_height(terrain, 14, 60), 0.0, 1e-6);
        tap(&game, KEY_4);
        CHECK_NEAR(terrain_height(terrain, 11, 60), 0.0, 1e-6);
        CHECK_NEAR(terrain_height(terrain, 14, 60), HILL_BUMP_M, 1e-6);
    }
    game_teardown(&game);
}

/* every key there is, gamepad buttons too; F1 is not one of them */
TEST(without_the_debug_keys_no_key_of_any_device_gives_a_debug_action) {
    InputConfig keys;
    input_config_defaults(&keys);
    input_config_drop_debug_keys(&keys);
    InputState *input = input_create(&keys);
    REQUIRE(input != NULL);
    for (int32_t key = KEY_NONE + 1; key < KEY_COUNT; key++) {
        input_begin_frame(input);
        input_key_down(input, (Key)key);
    }
    Input in;
    input_take_step(input, SIM_DT_S, &in);
    CHECK(in.pressed[ACT_JUMP] && in.pressed[ACT_DEBUG_HUD]); /* the others work */
    for (int32_t action = ACT_DEBUG_PAUSE; action < ACT_COUNT; action++) {
        CHECK(!in.pressed[action]);
    }
    input_destroy(input);
}

/* also what a pause did: each step's input is in the recording, the pause itself is not */
TEST_F(Game, recorded_debug_keys_play_back_to_the_same_state) {
    InputScript script;
    REQUIRE(input_script_init(&script, REPLAY_CAPACITY));
    input_record_to(fixture->input, &script);
    tap(fixture, KEY_RBRACKET);
    tap(fixture, KEY_P);
    tap(fixture, KEY_F6);
    tap(fixture, KEY_T);
    tap(fixture, KEY_P);
    frame(fixture);
    Scene replay;
    if (CHECK(scene_init(&replay, &(SceneConfig){ .sim = { .seed = 1 }, .cells_per_metre = 16 }))) {
        for (uint32_t step = 0; step < script.count; step++) {
            Input in = input_script_at(&script, step);
            scene_step(&replay, &in);
        }
        CHECK_INT(sim_hash(&replay.sim), sim_hash(&fixture->scene.sim));
        scene_shutdown(&replay);
    }
    input_script_shutdown(&script);
}

static void raise_a_hill(Sim *sim) {
    terrain_add_hill(&sim->terrain, (Vec2){ 100, 100 }, 1.0f, 2.0f);
}

static void raise_a_bump(Sim *sim, int32_t key) {
    terrain_add_hill(&sim->terrain, (Vec2){ (float)(11 + key), 60 }, HILL_BUMP_M, 0.2f);
}

static bool game_setup(Game *fixture) {
    return game_open(fixture, scene_find("core"), true);
}

static void game_teardown(Game *fixture) {
    input_destroy(fixture->input);
    scene_shutdown(&fixture->scene);
}

static bool game_open(Game *game, const SceneDef *def, bool with_debug_keys) {
    InputConfig keys;
    input_config_defaults(&keys);
    if (!with_debug_keys) {
        input_config_drop_debug_keys(&keys);
    }
    game->input = input_create(&keys);
    return game->input &&
           scene_init(&game->scene, &(SceneConfig){ def, { .seed = 1 }, VIEW_TOPDOWN, 16 });
}

/* One display frame on the keys fed since the last one; the steps it ran. It is always worth one
 * step, never none or two by rounding, so only the debug keys can change the count. */
static int32_t frame(Game *game) {
    game->timestep.accumulator_s = 0;
    double elapsed_s = 1.5 * (double)SIM_DT_S;
    int32_t steps = debug_pace_steps(&game->pace, game->input, &game->timestep, elapsed_s);
    scene_run_steps(&game->scene, game->input, steps);
    input_begin_frame(game->input);
    return steps;
}

/* down for one frame and up for one: two steps, or while paused one at most */
static int32_t tap(Game *game, Key key) {
    input_key_down(game->input, key);
    int32_t steps = frame(game);
    input_key_up(game->input, key);
    return steps + frame(game);
}

static void one_frame_of(Game *game, double elapsed_s) {
    int32_t steps = debug_pace_steps(&game->pace, game->input, &game->timestep, elapsed_s);
    scene_run_steps(&game->scene, game->input, steps);
    input_begin_frame(game->input);
}

/* 5 a second, each down for half of its fifth of a second */
static void press_quickly(Game *game, Key key, int32_t presses, int32_t display_hz) {
    const int32_t half_frames = display_hz / 10;
    for (int32_t press = 0; press < presses; press++) {
        input_key_down(game->input, key);
        for (int32_t i = 0; i < half_frames; i++) {
            one_frame_of(game, 1.0 / display_hz);
        }
        input_key_up(game->input, key);
        for (int32_t i = 0; i < half_frames; i++) {
            one_frame_of(game, 1.0 / display_hz);
        }
    }
}

static Vec3 marker_pos(const Game *game) {
    return game->scene.sim.world.ents[game->scene.marker].pos;
}

static void check_clock(const Game *game, int32_t day_of_year, double day_s) {
    CHECK_INT(sim_clock(&game->scene.sim)->day_of_year, day_of_year);
    CHECK_NEAR(sim_clock(&game->scene.sim)->day_s, day_s, 1e-6);
}

static double degrees(double radians) {
    return radians / CELESTIAL_RAD_PER_DEG;
}
