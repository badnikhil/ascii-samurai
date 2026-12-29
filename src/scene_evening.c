/* scene evening: the village of the island at dusk with much to do within thirty metres: jars by the
 * well, a felled trunk beside the road for her horse to leap, a lantern to light an arrow at,
 * thatched roofs, and a tall pine for a bolt. */
#include "grass_sow.h"
#include "scene_list.h"

#define SUMMER_DAY 172
#define DUSK_S (19.5 * 3600)
/* metres from the middle of the village */
#define TRUNK_AT { -9.1f, -3.4f } /* beside the road that leads south-west */
#define TRUNK_TURN_RAD 2.06f /* square to that road */
#define BARE_M 3.0f /* round it, or the grass would hide it */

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
    const Vec2 bare = { BARE_M, BARE_M };
    grass_clear(&sim->grass, vec2_sub(trunk.at_m, bare), vec2_add(trunk.at_m, bare));
    village_add_prop(village, &VILLAGE_TRUNK, &trunk);
    village_make_solid(village, first, &sim->terrain, &sim->colliders);
    sim->hero_has_hat = true;
    sim_set_calendar(sim, SUMMER_DAY, DUSK_S);
}
