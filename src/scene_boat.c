/* scene boat: the shore of the lake at dusk, on the side of the village: the boat lies there. */
#include "scene_list.h"
#include "sim_boat.h"

#define DAY 186
#define DUSK_S (18.7 * 3600)
#define ASHORE_M 1.4f /* she stands there: so far from the edge of the water, */
#define ASIDE_M 2.6f  /* and from the boat */
#define EVENING_AIR { 0.5f, 0.2f }

static void setup(Sim *sim);
static void onto_shore(Sim *sim);

const SceneDef scene_boat = {
    .name = "boat",
    .summary = "the boat at the shore of the lake at dusk: E steps in, W A S D row; with --view world",
    .ground = SIM_GROUND_ISLAND,
    .setup = setup,
    .placed = onto_shore,
    .places = { { "start", { ISLAND_HOME_X_M, ISLAND_HOME_Y_M } } },
};

static void setup(Sim *sim) {
    scene_island_land(sim);
    sim_boat_lay(sim);
    sim->hero_has_hat = true;
    sim_set_calendar(sim, DAY, DUSK_S);
    wind_set_mean(&sim->wind, (Vec2)EVENING_AIR);
}

static void onto_shore(Sim *sim) {
    const BoatPose *boat = &sim->boat.pose;
    const Vec3 at = boat_point(boat, (Vec3){ -2.2f - ASHORE_M, ASIDE_M, 0 });
    sim->hero.facing_rad = sim->hero.heading_rad = boat->heading_rad - 0.5f;
    sim_place_hero(sim, (Vec2){ at.x, at.y });
}
