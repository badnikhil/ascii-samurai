/* scene waterfall: the island of the seed under a clear sky, and she stands by the pool of its
 * waterfall; for judging and filming that place. */
#include "grass_sow.h"
#include "scene_list.h"

#define DAY 186
#define HOUR_S (16.0 * 3600) /* the sun in the west: it shines on the water and into the spray */

static void setup(Sim *sim);

const SceneDef scene_waterfall = {
    .name = "waterfall",
    .summary = "the waterfall of the island in clear weather; best with --view world",
    .ground = SIM_GROUND_ISLAND,
    .setup = setup,
    .places = { { "start", { ISLAND_HOME_X_M, ISLAND_HOME_Y_M } } },
    .starts_at_fall = true,
};

static void setup(Sim *sim) {
    grass_sow(&sim->grass, sim_land(sim));
    sim_set_calendar(sim, DAY, HOUR_S);
}
