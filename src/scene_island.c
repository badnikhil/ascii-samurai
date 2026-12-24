/* scene island: the island of the seed, the world the game is played in. */
#include "grass_sow.h"
#include "scene_list.h"

#define PEOPLE_EACH_M 9.0f /* apart, where they start */
#define SHORTEST_WAY 6     /* points, up to 3 m apart */

static void setup(Sim *sim);
static void settle(Sim *sim);
static VillagerPath dry_way(const Biomes *map, PlaceKind place);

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
    settle(sim);
}

/* one near where she starts, on her way to the village, and the others round the village, one on
 * each path out of it */
static void settle(Sim *sim) {
    static const PlaceKind TO[] = { PLACE_VILLAGE, PLACE_VILLAGE, PLACE_SHRINE,
                                    PLACE_POND,    PLACE_BEACH,   PLACE_FOREST };
    for (int32_t i = 0; i < (int32_t)(sizeof TO / sizeof TO[0]); i++) {
        const VillagerPath way = dry_way(&sim->biomes, TO[i]);
        if (way.count < SHORTEST_WAY) {
            continue;
        }
        const int32_t in = (int32_t)(PEOPLE_EACH_M / 3) * (1 + i);
        const int32_t at = i == 0 ? way.count / 4 : way.count - 1 - in % way.count;
        const VillagerSpawn one = { .kind = (VillagerKind)(i % VILLAGER_KINDS),
                                    .at_m = way.points[at],
                                    .path = way };
        if (!sim_add_villager(sim, &one)) {
            return;
        }
    }
}

/* the end of a path at the village, as far out as no water crosses it: there are no bridges yet */
static VillagerPath dry_way(const Biomes *map, PlaceKind place) {
    const PathSpan span = map->paths[place];
    const Vec2 *points = map->path_points + span.first;
    int32_t first = span.count;
    while (first > 0) {
        const Biome here = biomes_at(map, points[first - 1].x, points[first - 1].y);
        if (here == BIOME_RIVER || here == BIOME_BROOK || here == BIOME_POND) {
            break;
        }
        first--;
    }
    return (VillagerPath){ points + first, span.count - first };
}
