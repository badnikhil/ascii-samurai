/* scene island: the island of the seed, the world the game is played in. */
#include "grass_sow.h"
#include "scene_list.h"

static void setup(Sim *sim);

/* the places lie on dry land on every island */
const SceneDef scene_island = {
    .name = "island",
    .summary = "the island of the seed; the game starts here",
    .ground = SIM_GROUND_ISLAND,
    .has_weather = true,
    .setup = setup,
    .script = scene_core_walk,
    .places = { { "start", { ISLAND_HOME_X_M, ISLAND_HOME_Y_M } },
                { "shore", { ISLAND_HOME_X_M, ISLAND_HOME_Y_M - 65 } },
                { "ridge", { ISLAND_HOME_X_M, ISLAND_HOME_Y_M + 310 } } },
};

static void setup(Sim *sim) {
    grass_sow(&sim->grass, sim_land(sim)); /* on the island that sim_init has made */
    const Vec2 start = { ISLAND_HOME_X_M, ISLAND_HOME_Y_M };
    deer_settle(&sim->deer, &sim->bodies, sim_land(sim), deer_home_near(sim_land(sim), start), 7);
}
