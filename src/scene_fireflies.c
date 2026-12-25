/* scene fireflies: a wild meadow on an evening of June, a little before the first of them come
 * out. The air hardly moves; the keys change the wind, and in a strong one they all sit. */
#include "grass_sow.h"
#include "scene_list.h"

#define JUNE_DAY 164 /* near the new moon */
#define EVENING_S (19.6 * 3600)
#define BREATH_MPS { 1.2f, 0.4f }

static void setup(Sim *sim);

const SceneDef scene_fireflies = {
    .name = "fireflies",
    .summary = "a meadow on a June evening: fireflies come out at dusk; best with --view world",
    .setup = setup,
    .places = { { "tall grass", { 42, 71 } }, { "edge of the turf", { 48, 64 } } },
    .on_key = scene_wind_key,
    .key_names = SCENE_WIND_KEY_NAMES,
};

static void setup(Sim *sim) {
    grass_sow(&sim->grass, sim_land(sim));
    sim_hold_weather(sim, REGIME_CLEAR); /* they do not come out in the rain */
    wind_set_mean(&sim->wind, (Vec2)BREATH_MPS);
    sim_set_calendar(sim, JUNE_DAY, EVENING_S);
}
