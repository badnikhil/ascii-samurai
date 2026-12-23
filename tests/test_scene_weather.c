/* scene weather: what its keys do to the weather, and the line of figures */
#include "check.h"

#include <string.h>

#include "scene.h"
#include "scene_panel.h"

#define COLS 200
#define ROWS 60

static bool weather_setup(Scene *fixture);
static void press(Scene *scene, Action action);
static void run(Scene *scene, float seconds);
static void read_line(const Scene *scene, char out_line[COLS + 1]);

FIXTURE(Scene, weather_setup, scene_shutdown)

TEST_F(Scene, keys_1_and_2_step_through_the_regimes_and_stop_at_the_ends) {
    const Atmosphere *air = sim_atmosphere(&fixture->sim);
    CHECK_INT(air->regime, REGIME_CLEAR);
    press(fixture, ACT_DEBUG_SCENE_2);
    CHECK_INT(air->regime, REGIME_CLEAR);
    for (int32_t i = 0; i < REGIME_COUNT + 2; i++) {
        press(fixture, ACT_DEBUG_SCENE_1);
    }
    CHECK_INT(air->regime, REGIME_STORM);
    CHECK(air->cloud_cover < 0.2f); /* it is still on its way */
    run(fixture, 20);
    CHECK(air->cloud_cover > 0.9f && vec2_len(air->wind_mean_mps) > 14);
    press(fixture, ACT_DEBUG_SCENE_2);
    CHECK_INT(air->regime, REGIME_HEAVY_RAIN);
}

/* it is open day, and within an hour and a half the sky has closed and it rains */
TEST_F(Scene, key_3_goes_to_just_before_a_rain_and_a_second_time_to_the_next) {
    const Atmosphere *air = sim_atmosphere(&fixture->sim);
    double last_day = 0;
    for (int32_t i = 0; i < 2; i++) {
        press(fixture, ACT_DEBUG_SCENE_3);
        CHECK(!air->is_held);
        CHECK(air->cloud_cover < 0.6f && air->rain_rate_mm_h <= 0);
        CHECK(sim_sky(&fixture->sim)->sun_lux > 5000);
        CHECK(air->calendar_day > last_day);
        last_day = air->calendar_day;
        run(fixture, 74);
        CHECK(air->cloud_cover > 0.8f && air->rain_rate_mm_h <= 0);
        run(fixture, 16);
        CHECK(air->rain_rate_mm_h > 0);
    }
}

TEST_F(Scene, key_4_lets_the_weather_go) {
    for (int32_t regime = REGIME_CLEAR; regime < REGIME_DRIZZLE; regime++) {
        press(fixture, ACT_DEBUG_SCENE_1);
    }
    CHECK(sim_atmosphere(&fixture->sim)->is_held);
    press(fixture, ACT_DEBUG_SCENE_4);
    const Atmosphere *air = sim_atmosphere(&fixture->sim);
    CHECK(!air->is_held);
    Atmosphere never_held;
    atmosphere_init(&never_held, &air->config, air->calendar_day);
    CHECK_INT(air->regime, never_held.regime);
    CHECK_INT(air->next, never_held.next);
}

TEST_F(Scene, line_of_figures_says_what_the_air_is_like_and_calls_cold_rain_snow) {
    char line[COLS + 1];
    read_line(fixture, line);
    CHECK(strstr(line, "10:00") && strstr(line, "clear held") && strstr(line, "clouds 0/8"));
    sim_hold_weather(&fixture->sim, REGIME_RAIN);
    read_line(fixture, line);
    CHECK(strstr(line, "rain held") && strstr(line, "clouds 8/8") && strstr(line, "from SE"));
    sim_set_calendar(&fixture->sim, 20, 5 * CLOCK_HOUR_S);
    read_line(fixture, line);
    CHECK(strstr(line, "snow held"));
    sim_set_calendar(&fixture->sim, 56, 9 * CLOCK_HOUR_S); /* 0.9 C */
    read_line(fixture, line);
    CHECK(strstr(line, "sleet held"));
    atmosphere_release(&fixture->sim.atmosphere);
    read_line(fixture, line);
    CHECK(strstr(line, "->") && strstr(line, " in "));
}

static bool weather_setup(Scene *fixture) {
    const SceneConfig config = {
        scene_find("weather"), { .seed = 7, .rain_pct = 100 }, VIEW_SIDE, 16
    };
    return scene_init(fixture, &config);
}

static void press(Scene *scene, Action action) {
    Input in = input_neutral();
    in.pressed[action] = true;
    scene_step(scene, &in);
}

static void run(Scene *scene, float seconds) {
    const Input idle = input_neutral();
    for (int32_t i = 0; i < (int32_t)(seconds * SIM_HZ); i++) {
        scene_step(scene, &idle);
    }
}

static void read_line(const Scene *scene, char out_line[COLS + 1]) {
    Grid hud;
    REQUIRE(grid_init(&hud, COLS, ROWS));
    grid_clear(&hud);
    scene_panel_weather_line(scene, &hud);
    for (int32_t col = 0; col < COLS; col++) {
        const uint8_t glyph = hud.cells[col].glyph;
        out_line[col] = (char)(glyph + GLYPH_FIRST);
    }
    out_line[COLS] = 0;
    grid_free(&hud);
}
