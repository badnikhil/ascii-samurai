/* scene bamboocut: clumps of thick bamboo at the edge of the meadow before the grove of the island,
 * by the evening light, for her blade. */
#include <math.h>

#include "grass_sow.h"
#include "hash.h"
#include "scene_list.h"

#define SUMMER_DAY 200
#define EVENING_S (17.2 * 3600)
#define WIND_MPS 1.2f

/* Timber bamboo of 8 to 12 cm. In the open, at the edge, it stays low and leafy: 7 to 9 m. That it
 * stands in clumps, how many there are and which way they hang is TASTE: what falls comes down in
 * the open, on the far side of her, where one sees it. */
#define FIRST_X_M 401.0f
#define FIRST_Y_M 404.0f
#define CLUMPS 5
#define CULMS 14 /* of a clump */
#define APART_M 0.135f /* so some 25 cm from one to the next */
#define THIN_M 0.080f
#define THICK_M 0.115f
#define SPIRAL_RAD 2.39996f /* from one to the next, as seeds stand in a sunflower: evenly */
#define HANGS_RAD 0.42f
#define HANGS_TO_RAD 2.5f /* counter-clockwise from the east */
#define CLUMP_SEED 0x7a1eu

static void setup(Sim *sim);
static bool set_clump(Sim *sim, Vec2 at, int32_t clump);

const SceneDef scene_bamboocut = {
    .name = "bamboocut",
    .summary = "thick bamboo to cut in the evening light: J cuts; best with --view world",
    .ground = SIM_GROUND_ISLAND,
    .setup = setup,
    .places = { { "before a clump", { FIRST_X_M + 1.0f, FIRST_Y_M - 1.8f } },
                { "in the grove", { 448.0f, 419.5f } },
                { "on the path", { 450.5f, 415.5f } },
                { "among the culms", { 452.0f, 440.0f } } },
    .on_key = scene_wind_key,
    .key_names = SCENE_WIND_KEY_NAMES,
};

static void setup(Sim *sim) {
    static const Vec2 FROM_FIRST[CLUMPS] = {
        { 0, 0 }, { 4.6f, 3.4f }, { -2.4f, 6.2f }, { 7.6f, -1.4f }, { 3.6f, 8.4f }
    };
    grass_sow(&sim->grass, sim_land(sim));
    wind_set_mean(&sim->wind, (Vec2){ WIND_MPS, 0.3f * WIND_MPS });
    sim_set_calendar(sim, SUMMER_DAY, EVENING_S);
    bool ok = true;
    for (int32_t i = 0; i < CLUMPS && ok; i++) {
        ok = set_clump(sim, vec2_add((Vec2){ FIRST_X_M, FIRST_Y_M }, FROM_FIRST[i]), i);
    }
    bamboo_settle(&sim->bamboo);
}

/* false when there is no room */
static bool set_clump(Sim *sim, Vec2 at, int32_t clump) {
    bool ok = true;
    for (int32_t i = 0; i < CULMS && ok; i++) {
        const float turn = SPIRAL_RAD * (float)i + (float)clump;
        const float out_m = APART_M * sqrtf((float)i + 0.3f);
        const float thick = hash_unit(i, clump, CLUMP_SEED);
        const float hangs = HANGS_RAD * (0.6f + 0.8f * hash_unit(i, clump, CLUMP_SEED + 4));
        const float to_rad = HANGS_TO_RAD + 1.2f * (hash_unit(i, clump, CLUMP_SEED + 5) - 0.5f);
        BambooCulm culm = { .x_m = at.x + out_m * cosf(turn),
                            .y_m = at.y + out_m * sinf(turn),
                            .seed = hash2_u32(i, clump, CLUMP_SEED + 1) };
        culm.radius_m = 0.5f * lerpf(THIN_M, THICK_M, thick);
        culm.height_m = lerpf(6.8f, 8.6f, thick) + hash_unit(i, clump, CLUMP_SEED + 2);
        culm.leaf_from = lerpf(0.28f, 0.40f, hash_unit(i, clump, CLUMP_SEED + 3));
        culm.ground_m = terrain_height(&sim->terrain, culm.x_m, culm.y_m);
        ok = bamboo_add(&sim->bamboo, &culm, vec2_rot((Vec2){ hangs, 0 }, to_rad), &sim->colliders);
    }
    return ok;
}
