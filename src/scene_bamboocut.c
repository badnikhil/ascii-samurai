/* scene bamboocut: thick bamboo at the edge of the meadow before the grove of the island,
 * by the evening light, for her blade. */
#include <math.h>

#include "grass_sow.h"
#include "hash.h"
#include "scene_list.h"

#define SUMMER_DAY 200
#define EVENING_S (17.2 * 3600)
#define WIND_MPS 1.2f

/* Timber bamboo of 8 to 11 cm. In the open, at the edge, it stays low and leafy: 7 to 9 m. How it
 * stands is TASTE: a crescent that she steps into, one culm beside the other as far from her as the
 * outer third of her blade is, and loose clumps behind it. All of it hangs outward, as clumps do,
 * so that what is cut has room to come down. */
#define HER_X_M 401.0f
#define HER_Y_M 404.0f
#define CRESCENT 9 /* open to the evening sun, or they stand in each other's shadow */
#define CRESCENT_FROM_RAD (-0.05f)
#define CRESCENT_M 1.08f
#define CRESCENT_STEP_RAD 0.25f /* counter-clockwise from the east */
#define CLUMPS 4
#define CLUMP_CULMS 9
#define APART_M 0.20f
#define SPIRAL_RAD 2.39996f /* from one to the next, as seeds stand in a sunflower: evenly */
#define THIN_M 0.080f
#define THICK_M 0.110f
#define HANGS_RAD 0.55f
#define STAND_SEED 0x7a1eu

static void setup(Sim *sim);
static bool set_culm(Sim *sim, Vec2 middle, Vec2 off, int32_t number);

const SceneDef scene_bamboocut = {
    .name = "bamboocut",
    .summary = "thick bamboo to cut in the evening light: J cuts; best with --view world",
    .ground = SIM_GROUND_ISLAND,
    .setup = setup,
    .places = { { "before the crescent", { HER_X_M - 0.5f, HER_Y_M - 1.1f } },
                { "in the grove", { 448.0f, 419.5f } },
                { "on the path", { 450.5f, 415.5f } },
                { "among the culms", { 452.0f, 440.0f } } },
    .on_key = scene_wind_key,
    .key_names = SCENE_WIND_KEY_NAMES,
};

static void setup(Sim *sim) {
    static const Vec2 CLUMP_AT[CLUMPS] = {
        { 5.5f, 1.2f }, { -3.4f, 5.4f }, { 2.6f, 7.6f }, { 8.8f, 5.0f }
    };
    const Vec2 her = { HER_X_M, HER_Y_M };
    grass_sow(&sim->grass, sim_land(sim));
    wind_set_mean(&sim->wind, (Vec2){ WIND_MPS, 0.3f * WIND_MPS });
    sim_set_calendar(sim, SUMMER_DAY, EVENING_S);
    bool ok = true;
    for (int32_t i = 0; i < CRESCENT && ok; i++) {
        const float turn = CRESCENT_FROM_RAD + CRESCENT_STEP_RAD * (float)i;
        const float far_m = CRESCENT_M + 0.10f * (hash_unit(i, 0, STAND_SEED) - 0.5f);
        ok = set_culm(sim, her, vec2_rot((Vec2){ far_m, 0 }, turn), i);
    }
    for (int32_t i = 0; i < CLUMPS * CLUMP_CULMS && ok; i++) {
        const float nth = (float)(i % CLUMP_CULMS);
        const Vec2 off = vec2_rot((Vec2){ APART_M * sqrtf(nth + 0.3f), 0 }, SPIRAL_RAD * nth);
        ok = set_culm(sim, vec2_add(her, CLUMP_AT[i / CLUMP_CULMS]), off, CRESCENT + i);
    }
    bamboo_settle(&sim->bamboo);
}

/* it hangs away from the middle; false when there is no room */
static bool set_culm(Sim *sim, Vec2 middle, Vec2 off, int32_t number) {
    const float thick = hash_unit(number, 1, STAND_SEED);
    const float hangs = HANGS_RAD * (0.7f + 0.6f * hash_unit(number, 2, STAND_SEED));
    BambooCulm culm = { .x_m = middle.x + off.x,
                        .y_m = middle.y + off.y,
                        .seed = hash2_u32(number, 3, STAND_SEED) };
    culm.radius_m = 0.5f * lerpf(THIN_M, THICK_M, thick);
    culm.height_m = lerpf(6.6f, 8.2f, thick) + hash_unit(number, 4, STAND_SEED);
    culm.leaf_from = lerpf(0.30f, 0.42f, hash_unit(number, 5, STAND_SEED));
    culm.ground_m = terrain_height(&sim->terrain, culm.x_m, culm.y_m);
    return bamboo_add(&sim->bamboo, &culm, vec2_scale(vec2_norm(off), hangs), &sim->colliders);
}
