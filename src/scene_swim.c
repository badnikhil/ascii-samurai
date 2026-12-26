/* scenes swim and lake: she stands on the bank of the pool of a river by day, and on the shore of
 * the lake at dusk; walk on into the water. */
#include "grass_sow.h"
#include "river_flow.h"
#include "scene_list.h"

#define DAY 186
#define DAY_S (10.5 * 3600)
#define DUSK_S (18.9 * 3600)
#define BANK_M 5.5f         /* from the middle of the river */
#define SHORE_M 1.5f        /* from the edge of the lake */
#define FROM_YAW (PI_F / 3) /* the camera looks that way: she enters away from it */

static void setup(Sim *sim);
static void setup_dusk(Sim *sim);
static void onto_bank(Sim *sim);
static void onto_shore(Sim *sim);

const SceneDef scene_swim = {
    .name = "swim",
    .summary = "the bank of a river that is deep enough to swim in, by day; best with --view world",
    .ground = SIM_GROUND_ISLAND,
    .setup = setup,
    .placed = onto_bank,
    .places = { { "start", { ISLAND_HOME_X_M, ISLAND_HOME_Y_M } } },
};
const SceneDef scene_lake = {
    .name = "lake",
    .summary = "the shore of the lake at dusk, to swim across it; best with --view world",
    .ground = SIM_GROUND_ISLAND,
    .setup = setup_dusk,
    .placed = onto_shore,
    .places = { { "start", { ISLAND_HOME_X_M, ISLAND_HOME_Y_M } } },
};

static void setup(Sim *sim) {
    grass_sow(&sim->grass, sim_land(sim));
    sim->hero_has_hat = true; /* its cord holds it on */
    sim_set_calendar(sim, DAY, DAY_S);
}

static void setup_dusk(Sim *sim) {
    grass_sow(&sim->grass, sim_land(sim));
    sim->hero_has_hat = true; /* its cord holds it on */
    sim_set_calendar(sim, DAY, DUSK_S);
}

/* not every seed has such a river: then she stays at home */
static void onto_bank(Sim *sim) {
    const Vec2 middle = sim->river_pool.at_m;
    if (sim->river_pool.deep_m <= 0) {
        return;
    }
    const Vec2 runs = vec2_norm(river_flow_near(&sim->terrain, middle));
    const Vec2 across = { -runs.y, runs.x }, looks = { cosf(FROM_YAW), sinf(FROM_YAW) };
    const float side = vec2_dot(across, looks) > 0 ? -BANK_M : BANK_M;
    sim_place_hero(sim, vec2_add(middle, vec2_scale(across, side)));
}

static void onto_shore(Sim *sim) {
    const Vec2 middle = sim->biomes.places[PLACE_POND].at_m;
    const Vec2 looks = { cosf(FROM_YAW), sinf(FROM_YAW) };
    float back_m = 0;
    Vec2 at = middle;
    while (terrain_height(&sim->terrain, at.x, at.y) < sim->biomes.pond_level_m) {
        back_m += 0.5f;
        at = vec2_sub(middle, vec2_scale(looks, back_m));
    }
    sim_place_hero(sim, vec2_sub(at, vec2_scale(looks, SHORE_M)));
}
