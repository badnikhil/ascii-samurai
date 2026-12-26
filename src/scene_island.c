/* scene island: the island of the seed, the world the game is played in. */
#include <stdio.h>

#include "grass_sow.h"
#include "rng.h"
#include "scene_list.h"

/* the start may lie in the bed of a river: see biomes_start */
const SceneDef scene_island = {
    .name = "island",
    .summary = "the island of the seed; the game starts here",
    .ground = SIM_GROUND_ISLAND,
    .has_weather = true,
    .setup = scene_island_setup,
    .script = scene_core_walk,
    .places = { { "start", { ISLAND_HOME_X_M, ISLAND_HOME_Y_M } },
                { "shore", { ISLAND_HOME_X_M, ISLAND_HOME_Y_M - 65 } },
                { "ridge", { ISLAND_HOME_X_M, ISLAND_HOME_Y_M + 310 } } },
};

void scene_island_setup(Sim *sim) {
    grass_sow(&sim->grass, sim_land(sim)); /* on the island that sim_init has made */
    village_make(&sim->village, sim_land(sim), sim->seed);
    village_add_colliders(&sim->village, &sim->terrain, &sim->colliders);
    village_clear_grass(&sim->village, &sim->grass);
    const TreesPlan plan = { rng_stream_seed(sim->seed, RNG_STREAM_TREES),
                             { ISLAND_HOME_X_M, ISLAND_HOME_Y_M },
                             &sim->village,
                             &sim->waterfall };
    trees_plant(&sim->trees, sim_land(sim), &plan);
    if (!trees_settle(&sim->trees, &sim->colliders)) {
        fprintf(stderr, "scene island: not every tree is solid\n");
    }
    const Vec2 start = { ISLAND_HOME_X_M, ISLAND_HOME_Y_M };
    deer_settle(&sim->deer, &sim->bodies, sim_land(sim), deer_home_near(sim_land(sim), start),
                DEER_HERD);
}
