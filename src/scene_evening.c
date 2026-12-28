/* scene evening: the village of the island at dusk with much to do within thirty metres: jars by the
 * well, a felled trunk on the grass west of it for her horse to leap, a lantern to light an arrow at,
 * thatched roofs, and a tall pine for a bolt. */
#include "scene_list.h"

#define SUMMER_DAY 172
#define DUSK_S (19.5 * 3600)
/* metres from the middle of the village */
#define TRUNK_AT { -18.5f, 2.2f } /* the road goes by at its north end */
#define TRUNK_TURN_RAD 1.52f /* square to the way from the well */

static void setup(Sim *sim);

const SceneDef scene_evening = {
    .name = "evening",
    .summary = "the village at dusk: jars, a trunk for her horse to leap, roofs and a pine; best with --view world",
    .ground = SIM_GROUND_ISLAND,
    .has_weather = true,
    .setup = setup,
    .places = { { "start", { ISLAND_HOME_X_M, ISLAND_HOME_Y_M } } },
};

static void setup(Sim *sim) {
    scene_island_setup(sim);
    Village *village = &sim->village;
    const int32_t first = village->prop_count;
    const Plot trunk = { vec2_add(village->middle_m, (Vec2)TRUNK_AT), VILLAGE_TRUNK.half_m,
                         TRUNK_TURN_RAD };
    village_add_prop(village, &VILLAGE_TRUNK, &trunk);
    village_make_solid(village, first, &sim->terrain, &sim->colliders);
    sim->hero_has_hat = true;
    sim_set_calendar(sim, SUMMER_DAY, DUSK_S);
}
