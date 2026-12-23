/* scene bones: scene hero with her skeleton in place of her body, the left limbs in red. */
#include "scene_list.h"
#include "view.h"

static void setup(Sim *sim);

const SceneDef scene_bones = {
    .name = "bones",
    .summary = "the same with her skeleton drawn instead of her body",
    .setup = setup,
    .places = { { "start", { 64, 64 } } },
    .debug_layers = DEBUG_LAYER_BONES,
};

static void setup(Sim *sim) {
    sim_set_calendar(sim, CLOCK_START_DAY_OF_YEAR, CLOCK_NOON_S);
}
