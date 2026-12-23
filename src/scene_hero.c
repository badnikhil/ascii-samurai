/* scene hero: level ground at noon and nothing on it but her: to look at how she moves, and her
 * hair and clothes with her and in a wind that the keys change. */
#include "scene_list.h"

static void setup(Sim *sim);

const SceneDef scene_hero = {
    .name = "hero",
    .summary = "level ground at noon, to watch her walk, run, stop and turn",
    .setup = setup,
    .places = { { "start", { 64, 64 } } },
    .on_key = scene_wind_key,
    .key_names = SCENE_WIND_KEY_NAMES,
};

static void setup(Sim *sim) {
    sim_set_calendar(sim, CLOCK_START_DAY_OF_YEAR, CLOCK_NOON_S);
    wind_set_mean(&sim->wind, SCENE_START_WIND_MPS);
}
