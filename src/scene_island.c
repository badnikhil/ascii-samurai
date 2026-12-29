/* scene island: the island of the seed, the world the game is played in. */
#include <stdio.h>

#include "grass_sow.h"
#include "rng.h"
#include "scene_list.h"
#include "sim_boat.h"
#include "sim_fowl.h"
#include "sim_fireworks.h"
#include "sim_rope_bridge.h"
#include "village_posts.h"

#define MEETS_M 14.0f      /* from her start to the first of them */
#define SHORTEST_WAY 6     /* points, up to 3 m apart */
#define GATE_FIRE_WIDE_M 0.24f
#define GATE_FIRE_UP_M 0.92f
#define GATE_FIRE_ASIDE_M 0.95f /* of the posts */

static void settle(Sim *sim);
static void light_gate(Sim *sim);
static int32_t point_off(VillagerPath path, Vec2 from, float off_m);
static VillagerPath dry_way(const Biomes *map, VillagerPath path, int32_t point);
static bool is_dry(const Biomes *map, Vec2 at);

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
    scene_island_land(sim);
    light_gate(sim);
    sim_boat_lay(sim);
    sim_fireworks_lay(sim);
    settle(sim);
    village_targets_stand(&sim->village, sim_land(sim), &sim->colliders);
    sim_fowl_settle(sim);
    sim->archery.is_worn = true;
}

/* a brazier on each side of the torii; the village lights them at dusk */
static void light_gate(Sim *sim) {
    const Plot *torii = &sim->village.torii;
    for (int32_t side = -1; side <= 1 && sim->village.has_torii; side += 2) {
        const Vec2 at = plot_to_world(
            torii, (Vec2){ (float)side * (torii->half_m.x + GATE_FIRE_ASIDE_M), 0 });
        const Vec3 foot = { at.x, at.y, terrain_height(&sim->terrain, at.x, at.y) };
        Fire *fire =
            fires_add(&sim->fires, (Vec3){ at.x, at.y, foot.z + GATE_FIRE_UP_M }, GATE_FIRE_WIDE_M);
        if (fire) {
            fire->up_m = GATE_FIRE_UP_M;
            fire->is_kept = fire->is_for_night = true;
        }
        const Shape bowl = shape_post(foot, GATE_FIRE_WIDE_M, GATE_FIRE_UP_M);
        colliders_add(&sim->colliders, &bowl, &SURFACE_STONE);
    }
}

void scene_island_land(Sim *sim) {
    grass_sow(&sim->grass, sim_land(sim)); /* on the island that sim_init has made */
    village_make(&sim->village, sim_land(sim), sim->seed);
    village_hang_cloth(&sim->village, sim_land(sim));
    village_add_colliders(&sim->village, &sim->terrain, &sim->colliders);
    village_clear_grass(&sim->village, &sim->grass);
    const TreesPlan plan = { rng_stream_seed(sim->seed, RNG_STREAM_TREES),
                             { ISLAND_HOME_X_M, ISLAND_HOME_Y_M },
                             &sim->village,
                             &sim->waterfall };
    trees_plant(&sim->trees, sim_land(sim), &plan);
    sim_rope_bridge_lay(sim);
    if (!trees_settle(&sim->trees, &sim->colliders)) {
        fprintf(stderr, "scene island: not every tree is solid\n");
    }
    const Vec2 start = { ISLAND_HOME_X_M, ISLAND_HOME_Y_M };
    deer_settle(&sim->deer, &sim->bodies, sim_land(sim), deer_home_near(sim_land(sim), start),
                DEER_HERD);
}

/* one on the path near where she starts, and those who live in the village */
static void settle(Sim *sim) {
    const Vec2 her = { ISLAND_HOME_X_M, ISLAND_HOME_Y_M };
    const PathSpan span = sim->biomes.paths[PLACE_VILLAGE];
    const VillagerPath all = { sim->biomes.path_points + span.first, span.count };
    const VillagerPath way = dry_way(&sim->biomes, all, point_off(all, her, MEETS_M));
    if (way.count >= SHORTEST_WAY) {
        const VillagerSpawn one = { .kind = VILLAGER_ELDER,
                                    .at_m = way.points[point_off(way, her, MEETS_M)],
                                    .path = way };
        sim_add_villager(sim, &one);
    }
    sim_people_village(sim, VILLAGERS_MAX - sim->villagers.count);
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
