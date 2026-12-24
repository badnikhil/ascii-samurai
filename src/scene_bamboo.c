/* scene bamboo: the grove of the island, at noon in a breeze that the keys change. */
#include "grass_sow.h"
#include "scene_list.h"

#define SUMMER_DAY 186
#define NOON_S (11.0 * 3600)

static void setup(Sim *sim);

/* the places are those of the island of seed 7 */
const SceneDef scene_bamboo = {
    .name = "bamboo",
    .summary = "the bamboo grove of the island in the wind; best with --view world",
    .ground = SIM_GROUND_ISLAND,
    .setup = setup,
    .places = { { "in the grove", { 445.5f, 421.0f } },
                { "before it", { 416.0f, 412.0f } },
                { "on the path", { 450.5f, 415.5f } },
                { "among the culms", { 452.0f, 440.0f } } },
    .on_key = scene_wind_key,
    .key_names = SCENE_WIND_KEY_NAMES,
};

static void setup(Sim *sim) {
    grass_sow(&sim->grass, sim_land(sim));
    wind_set_mean(&sim->wind, SCENE_START_WIND_MPS);
    sim_set_calendar(sim, SUMMER_DAY, NOON_S);
}
