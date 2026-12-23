/* scene windtunnel: level ground under a wind that the keys hold, drawn as arrows. */
#include "scene_list.h"
#include "view.h"

#define HELD_WINDS 4
#define TURN_RAD (TAU_F / 8)
#define SPEED_TOLERANCE_MPS 0.5f /* the length of a held wind is rounded */

/* light air, breeze, strong breeze, gale */
static const float HELD_WIND_MPS[HELD_WINDS] = { 2, 6, 11, 17 };
static const Vec2 START_WIND_MPS = { 5.638f, 2.052f }; /* 6 m/s, 20 degrees north of east */
static const Vec2 EAST = { 1, 0 };                     /* the way a dead calm starts to blow */

static void setup(Sim *sim);
static void on_key(Sim *sim, int32_t key);
static float next_stronger_mps(float mean_mps);
static float next_weaker_mps(float mean_mps);

enum { KEY_STRONGER, KEY_WEAKER, KEY_TURN, KEY_LET_GO };

const SceneDef scene_windtunnel = {
    .name = "windtunnel",
    .summary = "the wind drawn as arrows, on level ground",
    .setup = setup,
    .places = { { "start", { 64, 64 } } },
    .on_key = on_key,
    .key_names = { "stronger wind", "weaker", "turn it", "let it change by itself" },
    .debug_layers = DEBUG_LAYER_WIND,
};

static void setup(Sim *sim) {
    sim_set_calendar(sim, CLOCK_START_DAY_OF_YEAR, CLOCK_NOON_S);
    wind_set_mean(&sim->wind, START_WIND_MPS);
}

static void on_key(Sim *sim, int32_t key) {
    WindField *wind = &sim->wind;
    float mean_mps = vec2_len(wind->mean_mps);
    Vec2 heading = mean_mps > 0 ? vec2_norm(wind->mean_mps) : EAST;
    switch (key) {
    case KEY_STRONGER: wind_set_mean(wind, vec2_scale(heading, next_stronger_mps(mean_mps))); break;
    case KEY_WEAKER: wind_set_mean(wind, vec2_scale(heading, next_weaker_mps(mean_mps))); break;
    case KEY_TURN: wind_set_mean(wind, vec2_rot(wind->mean_mps, TURN_RAD)); break;
    case KEY_LET_GO: wind_follow_weather(wind); break;
    }
}

static float next_stronger_mps(float mean_mps) {
    for (int32_t i = 0; i < HELD_WINDS; i++) {
        if (HELD_WIND_MPS[i] > mean_mps + SPEED_TOLERANCE_MPS) {
            return HELD_WIND_MPS[i];
        }
    }
    return HELD_WIND_MPS[HELD_WINDS - 1];
}

static float next_weaker_mps(float mean_mps) {
    for (int32_t i = HELD_WINDS - 1; i >= 0; i--) {
        if (HELD_WIND_MPS[i] < mean_mps - SPEED_TOLERANCE_MPS) {
            return HELD_WIND_MPS[i];
        }
    }
    return HELD_WIND_MPS[0];
}
