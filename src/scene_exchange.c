/* scene exchange: one exchange of blows between her and the long-haired man, in the evening, seen
 * from near. Nobody plays: it runs by itself. */
#include "grass_place.h"
#include "grass_sow.h"
#include "scene_list.h"

#define PLACE_X_M 414.0f /* the bank of scene fight */
#define PLACE_Y_M 340.0f
#define SHE_LOOKS_RAD 1.05f
#define EVENING_DAY 172
#define EVENING_HOUR 18.0

static void setup(Sim *sim);
static void begin(Sim *sim);

const SceneDef scene_exchange = {
    .name = "exchange",
    .summary = "one exchange of blows, her against one man; it runs by itself",
    .ground = SIM_GROUND_ISLAND,
    .setup = setup,
    .placed = begin,
    .places = { { "the bank", { PLACE_X_M, PLACE_Y_M } } },
};

static void setup(Sim *sim) {
    sim_set_calendar(sim, EVENING_DAY, EVENING_HOUR * CLOCK_HOUR_S);
    grass_sow(&sim->grass, sim_land(sim));
    grass_tread_place(&sim->grass, (Vec2){ PLACE_X_M, PLACE_Y_M });
}

static void begin(Sim *sim) {
    sim->hero_has_hat = true;
    sim_begin_exchange(sim, (Vec2){ PLACE_X_M, PLACE_Y_M }, SHE_LOOKS_RAD);
}
