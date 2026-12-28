/* scene rope-bridge: the hanging bridge over the gorge below the waterfall, at dusk: she stands at
 * the post of its first bank and looks across. */
#include "scene_list.h"

#define DAY 172
#define DUSK_S (18.4 * 3600)
#define BEFORE_M 1.6f /* the posts */
#define EVENING_AIR { -2.6f, -1.8f }

static void setup(Sim *sim);
static void before_post(Sim *sim);

const SceneDef scene_rope_bridge = {
    .name = "rope-bridge",
    .summary = "a rope bridge over the gorge at dusk: walk and run on it, J cuts its ropes; with --view world",
    .ground = SIM_GROUND_ISLAND,
    .setup = setup,
    .placed = before_post,
    .places = { { "start", { ISLAND_HOME_X_M, ISLAND_HOME_Y_M } } },
    .on_key = scene_wind_key,
    .key_names = SCENE_WIND_KEY_NAMES,
};

static void setup(Sim *sim) {
    scene_island_land(sim);
    sim->hero_has_hat = true;
    sim->archery.is_worn = true;
    sim_set_calendar(sim, DAY, DUSK_S);
    wind_set_mean(&sim->wind, (Vec2)EVENING_AIR);
}

static void before_post(Sim *sim) {
    const RopeBridge *bridge = &sim->bridge;
    if (bridge->is_there) {
        sim->hero.facing_rad = sim->hero.heading_rad = atan2f(bridge->along.y, bridge->along.x);
        sim_place_hero(sim, (Vec2){ bridge->origin.x - BEFORE_M * bridge->along.x,
                                    bridge->origin.y - BEFORE_M * bridge->along.y });
    }
}
