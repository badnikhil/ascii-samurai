/* scene snowworld: the village in deep winter, snowed in, and snow still falls. Before the farmhouse
 * west of the square stand a few young pines to be cut, and a fire burns in its yard. */
#include "grass_sow.h"
#include "scene_list.h"

#define WINTER_DAY 25
#define MORNING_S (9.0 * 3600)
#define SNOW_MM_H 3.0f
#define FROST_C -4.0f
#define CALM_MPS { 0.8f, 0.2f }
#define FIRE_WIDE_M 0.42f
#define YARD_M 2.6f /* trodden bare round it */

/* metres from the middle of the village; the first is before her */
static const Tree PINES[] = {
    { { -8.4f, 2.4f, 0 }, 5.6f, 0.068f, 1.35f, 1.55f, 12, TREE_PINE, .leans_m = { 0.5f, -0.3f } },
    { { -17.5f, 1.9f, 0 }, 7.4f, 0.090f, 1.70f, 2.20f, 15, TREE_PINE, .leans_m = { 0, 0 } },
    { { -21.0f, 6.0f, 0 }, 6.2f, 0.075f, 1.50f, 1.90f, 31, TREE_PINE, .leans_m = { 0, 0 } },
};
static const Vec2 FIRE_M = { -4.8f, 6.0f }, HORSE_M = { -0.5f, -2.5f };

static void setup(Sim *sim);

const SceneDef scene_snowworld = {
    .name = "snowworld",
    .summary = "the village snowed in: cut a pine, walk under the eaves; best with --view world",
    .ground = SIM_GROUND_ISLAND,
    .has_weather = true,
    .setup = setup,
    .places = { { "start", { ISLAND_HOME_X_M, ISLAND_HOME_Y_M } } },
};

static Vec3 on_ground(const Sim *sim, Vec2 off_m) {
    const Vec2 at = vec2_add(sim_land(sim).biomes->places[PLACE_VILLAGE].at_m, off_m);
    return (Vec3){ at.x, at.y, terrain_height(&sim->terrain, at.x, at.y) };
}

static void setup(Sim *sim) {
    for (size_t i = 0; i < sizeof PINES / sizeof PINES[0]; i++) {
        Tree pine = PINES[i];
        pine.foot = on_ground(sim, (Vec2){ pine.foot.x, pine.foot.y });
        trees_add(&sim->trees, &pine);
    }
    scene_island_setup(sim); /* it settles these trees with its own */
    Fire *fire = fires_add(&sim->fires, on_ground(sim, FIRE_M), FIRE_WIDE_M);
    if (fire) {
        const Vec2 at = { fire->at.x, fire->at.y };
        grass_clear(&sim->grass, (Vec2){ at.x - YARD_M, at.y - YARD_M },
                    (Vec2){ at.x + YARD_M, at.y + YARD_M });
        fire->is_kept = true;
    }
    const Vec3 horse = on_ground(sim, HORSE_M);
    horse_settle(&sim->horse, &sim->bodies, sim_land(sim), (Vec2){ horse.x, horse.y }, 2.6f);
    sim->hero_has_hat = true;
    sim_set_calendar(sim, WINTER_DAY, MORNING_S);
    wind_set_mean(&sim->wind, (Vec2)CALM_MPS);
    sim_hold_snow(sim, SNOW_MM_H, FROST_C);
}
