/* scene fight: her fight against the three men on a level bank of the river. Nobody plays: it runs
 * by itself, computed as it is seen. */
#include "grass_sow.h"
#include "scene_list.h"

/* 20 cm of rise over the 15 m they need, the water 5.5 m behind her */
#define PLACE_X_M 414.0f
#define PLACE_Y_M 340.0f
#define THEY_COME_FROM_RAD (-0.384f)
#define FIGHT_SEED \
    14 /* the clash and all three blades on hers, by the count of 60 on this ground */
#define FIGHT_DAY 172
#define FIGHT_HOUR 7.4 /* light from behind them, from the right; by measure */

static void setup(Sim *sim);
static void begin(Sim *sim);

const SceneDef scene_fight = {
    .name = "fight",
    .summary = "three men come for her at the river; it runs by itself",
    .ground = SIM_GROUND_ISLAND,
    .setup = setup,
    .placed = begin,
    .places = { { "the bank", { PLACE_X_M, PLACE_Y_M } } },
};

static void setup(Sim *sim) {
    sim_set_calendar(sim, FIGHT_DAY, FIGHT_HOUR * CLOCK_HOUR_S);
    grass_sow(&sim->grass, sim_land(sim));
}

static void begin(Sim *sim) {
    sim->hero_has_hat = true;
    sim_begin_duel(sim, FIGHT_SEED, (Vec2){ PLACE_X_M, PLACE_Y_M },
                   (Vec2){ cosf(THEY_COME_FROM_RAD), sinf(THEY_COME_FROM_RAD) });
}
