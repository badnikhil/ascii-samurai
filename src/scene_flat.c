/* scene flat: level ground and nothing on it, so it starts at once. For quick debug runs, and the
 * run, replay and window checks of `make test`. */
#include "scene_list.h"

static void setup(Sim *sim);

const SceneDef scene_flat = {
    .name = "flat",
    .summary = "level ground, nothing else; starts fastest",
    .setup = setup,
    .script = scene_core_walk,
    .places = { { "start", { 48, 64 } } },
};

static void setup(Sim *sim) {
    (void)sim; /* a fresh sim is level ground already */
}
