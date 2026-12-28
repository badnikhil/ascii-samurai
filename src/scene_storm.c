/* scene storm: a thunderstorm by night at the lake of the island. She stands in the grass on one
 * shore, a lone pine on the other. A headless run has a bolt far off, then one into the pine. */
#include <math.h>

#include "scene_list.h"
#include "sim_storm.h"

#define DAY 200
#define NIGHT_S (20.6 * 3600)
#define SHORE_OFF_M { -15.0f, -20.0f } /* she, from the middle of the lake */
#define PINE_OFF_M { 31.0f, -8.0f }    /* of seed 7; elsewhere the highest thing there */
#define FAR_OFF_M { 1050.0f, 150.0f }
#define LOOKS_EAST { 8, -6, 15 }

static void setup(Sim *sim);
static void onto_shore(Sim *sim);
static void on_key(Sim *sim, int32_t key);
static void script(Input *in, uint32_t step);
static Vec2 from_lake(const Sim *sim, Vec2 off_m);

const SceneDef scene_storm = {
    .name = "storm",
    .summary = "a thunderstorm by night: the lake, and a lone pine beyond it; best with --view world",
    .ground = SIM_GROUND_ISLAND,
    .setup = setup,
    .placed = onto_shore,
    .script = script,
    .places = { { "start", { ISLAND_HOME_X_M, ISLAND_HOME_Y_M } } },
    .seen_from = LOOKS_EAST,
    .on_key = on_key,
    .key_names = { "a bolt far off", "one into the pine", "the front comes: wind, then rain",
                   "a clear night" },
};

static void setup(Sim *sim) {
    scene_island_land(sim);
    sim->hero_has_hat = true;
    sim_set_calendar(sim, DAY, NIGHT_S);
    sim_hold_weather(sim, REGIME_STORM);
}

static void onto_shore(Sim *sim) {
    sim_place_hero(sim, from_lake(sim, (Vec2)SHORE_OFF_M));
}

static void on_key(Sim *sim, int32_t key) {
    switch (key) {
    case 0: sim_storm_strike(sim, from_lake(sim, (Vec2)FAR_OFF_M)); break;
    case 1: sim_storm_strike(sim, from_lake(sim, (Vec2)PINE_OFF_M)); break;
    case 2: atmosphere_hold(&sim->atmosphere, REGIME_STORM); break;
    default: sim_hold_weather(sim, REGIME_CLEAR); break;
    }
}

static void script(Input *in, uint32_t step) {
    *in = input_neutral();
    in->pressed[ACT_DEBUG_SCENE_1] = step == 1 * SIM_HZ;
    in->pressed[ACT_DEBUG_SCENE_2] = step == 7 * SIM_HZ;
}

static Vec2 from_lake(const Sim *sim, Vec2 off_m) {
    return vec2_add(sim->biomes.places[PLACE_POND].at_m, off_m);
}
