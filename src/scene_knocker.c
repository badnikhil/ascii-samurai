/* scene knocker: the garden of scene lane at dusk, she beside the water knocker. */
#include "lane_set.h"
#include "scene_list.h"

#define DUSK_DAY 200
#define DUSK_S (19.4 * 3600)
#define RAIN_MM_H 12

static void setup(Sim *sim);
static void on_key(Sim *sim, int32_t key);

const SceneDef scene_knocker = {
    .name = "knocker",
    .summary = "a garden at dusk: bamboo fills with water, tips and knocks; hold E beside it",
    .setup = setup,
    .places = { { "by the pond", { 62.4f, 64.2f } }, { "beside it", { 63.5f, 63.8f } } },
    .seen_from = { 20, 31, 6.4f }, /* the pour stands before dark water */
    .on_key = on_key,
    .key_names = { "rain", "a clear sky" },
    .dress = lane_dress,
};

static void setup(Sim *sim) {
    scene_find("lane")->setup(sim);
    sim_set_calendar(sim, DUSK_DAY, DUSK_S);
}

static void on_key(Sim *sim, int32_t key) {
    sim_hold_rain(sim, key == 0 ? RAIN_MM_H : 0);
}
