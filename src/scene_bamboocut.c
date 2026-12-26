/* scene bamboocut: a stand of thin bamboo before the grove of the island, by the evening light, for
 * her blade. */
#include <math.h>

#include "grass_sow.h"
#include "hash.h"
#include "scene_list.h"

#define SUMMER_DAY 200
#define EVENING_S (17.4 * 3600)
#define WIND_MPS 1.6f

/* A stand of golden bamboo: 3.8 culms a square metre (a count in Cameroon, 38 017 a hectare), most
 * of them under 9 cm thick and 2 to 12 m tall (USDA, Fire Effects Information System). These are
 * its thinner ones. */
#define STAND_X_M 405.0f
#define STAND_Y_M 404.0f
#define STAND_HALF_M 5.5f
#define APART_M 0.51f
#define THIN_M 0.024f
#define THICK_M 0.050f
#define STAND_SEED 0x7a1eu

static void setup(Sim *sim);
static void set_stand(Sim *sim);
static BambooCulm thin_culm(const Sim *sim, int32_t ix, int32_t iy);

const SceneDef scene_bamboocut = {
    .name = "bamboocut",
    .summary = "bamboo to cut in the evening light: J cuts; best with --view world",
    .ground = SIM_GROUND_ISLAND,
    .setup = setup,
    .places = { { "before the thin stand", { STAND_X_M - STAND_HALF_M - 1.4f, STAND_Y_M } },
                { "in the grove", { 448.0f, 419.5f } },
                { "on the path", { 450.5f, 415.5f } },
                { "among the culms", { 452.0f, 440.0f } } },
    .on_key = scene_wind_key,
    .key_names = SCENE_WIND_KEY_NAMES,
};

static void setup(Sim *sim) {
    grass_sow(&sim->grass, sim_land(sim));
    wind_set_mean(&sim->wind, (Vec2){ WIND_MPS, 0.3f * WIND_MPS });
    sim_set_calendar(sim, SUMMER_DAY, EVENING_S);
    set_stand(sim);
}

/* one to a square, up to a ragged rim */
static void set_stand(Sim *sim) {
    const int32_t side = (int32_t)(2 * STAND_HALF_M / APART_M);
    bool ok = true;
    for (int32_t i = 0; i < side * side && ok; i++) {
        const int32_t ix = i % side, iy = i / side;
        const float x = 2 * ((float)ix + 0.5f) / (float)side - 1;
        const float y = 2 * ((float)iy + 0.5f) / (float)side - 1;
        if (sqrtf(x * x + y * y) + 0.12f * hash_unit(ix, iy, STAND_SEED) < 1) {
            const BambooCulm culm = thin_culm(sim, ix, iy);
            ok = bamboo_add(&sim->bamboo, &culm, &sim->colliders);
        }
    }
    bamboo_settle(&sim->bamboo);
}

static BambooCulm thin_culm(const Sim *sim, int32_t ix, int32_t iy) {
    const float thick = hash_unit(ix, iy, STAND_SEED + 1);
    const float off_x = 0.7f * hash_unit(ix, iy, STAND_SEED + 2) + 0.15f;
    const float off_y = 0.7f * hash_unit(ix, iy, STAND_SEED + 3) + 0.15f;
    BambooCulm culm = { .x_m = STAND_X_M - STAND_HALF_M + APART_M * ((float)ix + off_x),
                        .y_m = STAND_Y_M - STAND_HALF_M + APART_M * ((float)iy + off_y),
                        .seed = hash2_u32(ix, iy, STAND_SEED + 4) };
    culm.radius_m = 0.5f * lerpf(THIN_M, THICK_M, thick);
    culm.height_m = lerpf(3.6f, 7.0f, thick) + hash_unit(ix, iy, STAND_SEED + 5) - 0.5f;
    culm.leaf_from = lerpf(0.36f, 0.50f, hash_unit(ix, iy, STAND_SEED + 6));
    culm.ground_m = terrain_height(&sim->terrain, culm.x_m, culm.y_m);
    return culm;
}
