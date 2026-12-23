/* scene meadow: a wild meadow on level ground with one hill. A breeze blows, and the keys
 * change it. */
#include "grass_sow.h"
#include "scene_list.h"

#define HILL_HEIGHT_M 2.5f
#define HILL_RADIUS_M 9.0f

static const Vec2 HILL_CENTRE_M = { 64.0f, 64.0f };
static const Vec2 START_WIND_MPS = { 5.638f, 2.052f }; /* 6 m/s, 20 degrees north of east */

static void setup(Sim *sim);

const SceneDef scene_meadow = {
    .name = "meadow",
    .summary = "grass: tall and short stretches, clumps, bare patches, in the wind",
    .setup = setup,
    .places = { { "edge of the turf", { 48, 64 } },
                { "tall grass", { 42, 71 } },
                { "hill top", { 64, 64 } },
                { "short turf", { 56, 57 } } },
    .on_key = scene_wind_key,
    .key_names = SCENE_WIND_KEY_NAMES,
};

static void setup(Sim *sim) {
    terrain_add_hill(&sim->terrain, HILL_CENTRE_M, HILL_HEIGHT_M, HILL_RADIUS_M);
    grass_sow(&sim->grass, &sim->terrain);
    wind_set_mean(&sim->wind, START_WIND_MPS);
}
