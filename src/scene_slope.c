/* scene slope: level ground and four ramps side by side that rise to the north, each steeper than
 * the one before it: for how she climbs, comes down and slides. */
#include <math.h>
#include <stdio.h>

#include "scene_list.h"

#define RAMPS 4
#define RAMP_WIDTH_M 20
#define FIRST_RAMP_X_M 24
#define RAMP_FOOT_Y_M 60
#define RAMP_TOP_M 15.0f
#define FOOT_Y_M 57.0f /* where the places are */
#define RAMP_MIDDLE_X_M(i) (FIRST_RAMP_X_M + RAMP_WIDTH_M * ((float)(i) + 0.5f))
#define THROW_FROM_M 2.0f
#define THROW_MPS 9.0f

static const float RAMP_DEG[RAMPS] = { 10, 20, 30, 40 };

static void setup(Sim *sim);
static void on_key(Sim *sim, int32_t key);

const SceneDef scene_slope = {
    .name = "slope",
    .summary = "ramps of 10, 20, 30 and 40 degrees to run up, down and slide on",
    .setup = setup,
    .places = { { "10 degrees", { RAMP_MIDDLE_X_M(0), FOOT_Y_M } },
                { "20 degrees", { RAMP_MIDDLE_X_M(1), FOOT_Y_M } },
                { "30 degrees", { RAMP_MIDDLE_X_M(2), FOOT_Y_M } },
                { "40 degrees", { RAMP_MIDDLE_X_M(3), FOOT_Y_M } } },
    .on_key = on_key,
    .key_names = { "a stone at her" },
};

static void setup(Sim *sim) {
    Terrain *t = &sim->terrain;
    sim_set_calendar(sim, CLOCK_START_DAY_OF_YEAR, 10 * CLOCK_HOUR_S);
    for (int32_t i = 0; i < RAMPS; i++) {
        const float rise = tanf(RAMP_DEG[i] * PI_F / 180);
        const int32_t west = FIRST_RAMP_X_M + RAMP_WIDTH_M * i;
        for (int32_t y = RAMP_FOOT_Y_M; y < t->posts_y; y++) {
            for (int32_t x = west; x < west + RAMP_WIDTH_M; x++) {
                t->height[x + y * t->posts_x] =
                    fminf(rise * (float)(y - RAMP_FOOT_Y_M), RAMP_TOP_M);
            }
        }
    }
    terrain_update_height_bounds(t);
}

/* at her chest, from the west */
static void on_key(Sim *sim, int32_t key) {
    (void)key;
    Vec3 from = sim_hero_motion(sim).pos;
    from.x -= THROW_FROM_M;
    from.z += 1.3f;
    if (!stones_add(&sim->stones, &sim->bodies, from, (Vec3){ THROW_MPS, 0, 1 })) {
        fprintf(stderr, "scene slope: no room for a stone\n");
    }
}
