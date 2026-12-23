/* scene hero: level ground at noon and nothing on it but her: to look at how she moves. */
#include "scene_list.h"

static void setup(Sim *sim);

const SceneDef scene_hero = {
    .name = "hero",
    .summary = "level ground at noon, to watch her walk, run, stop and turn",
    .setup = setup,
    .places = { { "start", { 64, 64 } } },
};

static void setup(Sim *sim) {
    sim_set_calendar(sim, CLOCK_START_DAY_OF_YEAR, CLOCK_NOON_S);
}
