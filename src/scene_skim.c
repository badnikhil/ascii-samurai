/* scene skim: the pond of the island at dusk, the full moon just up and no wind: she stands at its
 * near shore, where loose stones lie. For skipping stones and for judging it. */
#include <math.h>

#include "grass_sow.h"
#include "scene_list.h"

#define DAY 186   /* the full moon rises at sunset */
#define HOUR 20.0 /* the sun 9 degrees down, the moon 7 up */
#define CALM_MPS { 0.35f, 0.2f }
#define FACES_RAD (PI_F / 3) /* away from the camera, over the water */
#define STANDS_UP_M 0.14f    /* so far over the water */

static void setup(Sim *sim);
static void stand_at_shore(Sim *sim);

const SceneDef scene_skim = {
    .name = "skim",
    .summary = "a calm pond at dusk: E picks up a stone, F held and let go skips it",
    .ground = SIM_GROUND_ISLAND,
    .setup = setup,
    .placed = stand_at_shore,
    .moon_wide = 0.030f, /* low as it stands it looks larger */
    .moon_hangs = { 0.006f, 0.112f }, /* where a good throw patters out, 13 m before her */
    .places = { { "home", { ISLAND_HOME_X_M, ISLAND_HOME_Y_M } } },
};

static void setup(Sim *sim) {
    clock_set_time_scale(&sim->clock, 1); /* the evening stands still: the end is as the start */
    sim_set_calendar(sim, DAY, HOUR * CLOCK_HOUR_S);
    wind_set_mean(&sim->wind, (Vec2)CALM_MPS);
    grass_sow(&sim->grass, sim_land(sim));
}

/* from the middle of the pond towards the camera, until the ground is dry */
static void stand_at_shore(Sim *sim) {
    const float level_m = sim->biomes.pond_level_m;
    const Vec2 step = { -0.1f * cosf(FACES_RAD), -0.1f * sinf(FACES_RAD) };
    Vec2 at = sim->biomes.places[PLACE_POND].at_m;
    while (terrain_height(&sim->terrain, at.x, at.y) < level_m + STANDS_UP_M && at.x > 1 &&
           at.y > 1) {
        at = vec2_add(at, step);
    }
    sim->hero.facing_rad = sim->hero.heading_rad = FACES_RAD;
    sim_place_hero(sim, at);
}
