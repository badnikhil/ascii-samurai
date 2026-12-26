/* scene bamboocut: clumps of thin bamboo on the meadow before the grove of the island, by the
 * evening light, for her blade. */
#include <math.h>

#include "grass_sow.h"
#include "hash.h"
#include "scene_list.h"

#define SUMMER_DAY 200
#define EVENING_S (17.4 * 3600)
#define WIND_MPS 1.6f

/* Bamboos that do not run stand in clumps, culm beside culm. Kinds of that size are 3 to 7 m tall;
 * how many clumps and how thick is TASTE: a blow goes through most of one, and what falls comes
 * down where one sees it. */
#define FIRST_X_M 400.0f
#define FIRST_Y_M 404.0f
#define CLUMPS 7
#define CULMS 10 /* of a clump */
#define APART_M 0.18f
#define THIN_M 0.030f
#define THICK_M 0.052f
#define SPIRAL_RAD 2.39996f /* from one to the next, as seeds stand in a sunflower: evenly */
#define CLUMP_SEED 0x7a1eu

static void setup(Sim *sim);
static bool set_clump(Sim *sim, Vec2 at, int32_t clump);

const SceneDef scene_bamboocut = {
    .name = "bamboocut",
    .summary = "bamboo to cut in the evening light: J cuts; best with --view world",
    .ground = SIM_GROUND_ISLAND,
    .setup = setup,
    .places = { { "before a clump", { FIRST_X_M - 2.2f, FIRST_Y_M } },
                { "in the grove", { 448.0f, 419.5f } },
                { "on the path", { 450.5f, 415.5f } },
                { "among the culms", { 452.0f, 440.0f } } },
    .on_key = scene_wind_key,
    .key_names = SCENE_WIND_KEY_NAMES,
};

static void setup(Sim *sim) {
    static const Vec2 FROM_FIRST[CLUMPS] = { { 0, 0 },       { 3.4f, 1.9f }, { 3.1f, -2.6f },
                                             { 7.0f, 0.2f }, { 6.6f, 4.6f }, { 10.4f, 2.7f },
                                             { 9.8f, -2.2f } };
    grass_sow(&sim->grass, sim_land(sim));
    wind_set_mean(&sim->wind, (Vec2){ WIND_MPS, 0.3f * WIND_MPS });
    sim_set_calendar(sim, SUMMER_DAY, EVENING_S);
    bool ok = true;
    for (int32_t i = 0; i < CLUMPS && ok; i++) {
        ok = set_clump(sim, vec2_add((Vec2){ FIRST_X_M, FIRST_Y_M }, FROM_FIRST[i]), i);
    }
    bamboo_settle(&sim->bamboo);
}

/* the thick and tall ones in the middle; false when there is no room */
static bool set_clump(Sim *sim, Vec2 at, int32_t clump) {
    bool ok = true;
    for (int32_t i = 0; i < CULMS && ok; i++) {
        const float turn = SPIRAL_RAD * (float)i + (float)clump;
        const float out_m = APART_M * sqrtf((float)i + 0.3f);
        const float thick = 1 - 0.8f * hash_unit(i, clump, CLUMP_SEED) * (float)i / CULMS;
        BambooCulm culm = { .x_m = at.x + out_m * cosf(turn),
                            .y_m = at.y + out_m * sinf(turn),
                            .seed = hash2_u32(i, clump, CLUMP_SEED + 1) };
        culm.radius_m = 0.5f * lerpf(THIN_M, THICK_M, thick);
        culm.height_m = lerpf(4.2f, 6.8f, thick) + hash_unit(i, clump, CLUMP_SEED + 2);
        culm.leaf_from = lerpf(0.40f, 0.52f, hash_unit(i, clump, CLUMP_SEED + 3));
        culm.ground_m = terrain_height(&sim->terrain, culm.x_m, culm.y_m);
        ok = bamboo_add(&sim->bamboo, &culm, &sim->colliders);
    }
    return ok;
}
