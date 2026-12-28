/* scene templebell: the bell tower at the edge of the village, snowed in, three days before the new
 * year, at dusk. She stands a few steps from the rope. */
#include "bell_tower.h"
#include "scene_list.h"

#define YEAR_ENDS_DAY 362
#define DUSK_S (16.9 * 3600)
#define SNOW_MM_H 1.6f
#define FROST_C -3.0f
#define CALM_MPS { 0.9f, 0.3f }
#define STANDS_OFF_M 1.6f /* the rope */

static void setup(Sim *sim);
static void placed(Sim *sim);

const SceneDef scene_templebell = {
    .name = "templebell",
    .summary = "the temple bell in the snow: hold E at the rope and let go; best with --view world",
    .ground = SIM_GROUND_ISLAND,
    .has_weather = true,
    .setup = setup,
    .placed = placed,
    .places = { { "start", { ISLAND_HOME_X_M, ISLAND_HOME_Y_M } } },
};

static void setup(Sim *sim) {
    scene_island_setup(sim);
    sim->hero_has_hat = true;
    sim_set_calendar(sim, YEAR_ENDS_DAY, DUSK_S);
    wind_set_mean(&sim->wind, (Vec2)CALM_MPS);
    sim_hold_snow(sim, SNOW_MM_H, FROST_C);
}

static void placed(Sim *sim) {
    if (sim->bell.is_there) {
        const Vec2 off = vec2_scale(sim->bell.out, STANDS_OFF_M);
        sim_place_hero(sim, vec2_add(bell_stand_m(&sim->bell, 0), off));
        sim->hero.facing_rad = sim->hero.heading_rad =
            atan2f(-sim->bell.out.y, -sim->bell.out.x);
    }
}
