/* scene island: the island of the seed, the world the game is played in. */
#include "grass_sow.h"
#include "scene_list.h"

#define PEOPLE_EACH_M 9.0f /* apart, where they start */
#define MEETS_M 14.0f      /* from her start to the first of them */
#define SHORTEST_WAY 6     /* points, up to 3 m apart */

static void setup(Sim *sim);
static void settle(Sim *sim);
static int32_t point_off(VillagerPath path, Vec2 from, float off_m);
static VillagerPath dry_way(const Biomes *map, VillagerPath path, int32_t point);
static bool is_dry(const Biomes *map, Vec2 at);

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

/* one near where she starts, and the others round the village, one on each path out of it */
static void settle(Sim *sim) {
    const Vec2 her = { ISLAND_HOME_X_M, ISLAND_HOME_Y_M };
    static const PlaceKind TO[] = { PLACE_VILLAGE, PLACE_VILLAGE, PLACE_SHRINE,
                                    PLACE_POND,    PLACE_BEACH,   PLACE_FOREST };
    for (int32_t i = 0; i < (int32_t)(sizeof TO / sizeof TO[0]); i++) {
        const PathSpan span = sim->biomes.paths[TO[i]];
        const VillagerPath all = { sim->biomes.path_points + span.first, span.count };
        const VillagerPath way =
            dry_way(&sim->biomes, all, i == 0 ? point_off(all, her, MEETS_M) : all.count - 1);
        if (way.count < SHORTEST_WAY) {
            continue;
        }
        const int32_t in = (int32_t)(PEOPLE_EACH_M / 3) * (1 + i);
        const int32_t at = i == 0 ? point_off(way, her, MEETS_M) : way.count - 1 - in % way.count;
        const VillagerSpawn one = { .kind = (VillagerKind)(i % VILLAGER_KINDS),
                                    .at_m = way.points[at],
                                    .path = way };
        if (!sim_add_villager(sim, &one)) {
            return;
        }
    }
}

/* the point of a path that is nearest to so far off */
static int32_t point_off(VillagerPath path, Vec2 from, float off_m) {
    int32_t best = 0;
    float best_m = INFINITY;
    for (int32_t i = 0; i < path.count; i++) {
        const float far_m = vec2_len(vec2_sub(path.points[i], from));
        if (fabsf(far_m - off_m) < best_m) {
            best_m = fabsf(far_m - off_m);
            best = i;
        }
    }
    return best;
}

/* the piece of a path round a point that no water crosses: there are no bridges yet */
static VillagerPath dry_way(const Biomes *map, VillagerPath path, int32_t point) {
    int32_t first = point, last = point;
    while (first > 0 && is_dry(map, path.points[first - 1])) {
        first--;
    }
    while (last < path.count - 1 && is_dry(map, path.points[last + 1])) {
        last++;
    }
    const bool any = path.count > 0 && is_dry(map, path.points[point]);
    return (VillagerPath){ path.points + (any ? first : 0), any ? last - first + 1 : 0 };
}

static bool is_dry(const Biomes *map, Vec2 at) {
    const Biome here = biomes_at(map, at.x, at.y);
    return here != BIOME_RIVER && here != BIOME_BROOK && here != BIOME_POND;
}
