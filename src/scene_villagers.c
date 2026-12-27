/* scene villagers: level ground, a trodden round and three people on it beside her: to see how they
 * are built, dressed and move, and what they make of her. */
#include "scene_list.h"

#define NIGHT_DAY 200
#define EVENING_S (21.5 * 3600)
#define MORNING_S (10.0 * 3600)
#define BESIDE_M 1.4f

static void setup(Sim *sim);
static void on_key(Sim *sim, int32_t key);

/* the round they walk, south of where she stands */
static const Vec2 ROUND[] = { { 58, 61.5f }, { 64, 60.8f }, { 70, 61.5f },
                              { 73, 58 },    { 70, 54.5f }, { 64, 54 },
                              { 58, 54.5f }, { 55, 58 },    { 58, 61.5f } };
#define ROUND_POINTS ((int32_t)(sizeof ROUND / sizeof ROUND[0]))

const SceneDef scene_villagers = {
    .name = "villagers",
    .summary = "an old man, a woman and a farmer beside her; B bows",
    .setup = setup,
    .places = { { "among them", { 64, 64 } }, { "inside their round", { 64, 57.6f } } },
    .on_key = on_key,
    .key_names = { "they walk", "they stand", "they work", "day or night" },
};

static void setup(Sim *sim) {
    sim_set_calendar(sim, NIGHT_DAY, MORNING_S);
    wind_set_mean(&sim->wind, SCENE_START_WIND_MPS);
    for (int32_t i = 0; i < VILLAGER_KINDS; i++) {
        const float x = 64 + BESIDE_M * (float)(i < 1 ? -1 : i);
        const VillagerSpawn one = { .kind = (VillagerKind)i,
                                    .at_m = { x, 64 },
                                    .heading_rad = -PI_F / 2,
                                    .path = { ROUND, ROUND_POINTS } };
        sim_add_villager(sim, &one);
    }
}

static void on_key(Sim *sim, int32_t key) {
    if (key == SCENE_KEYS - 1) {
        const bool is_day = sim_sky(sim)->sun_dir.z > 0;
        sim_set_calendar(sim, NIGHT_DAY, is_day ? EVENING_S : MORNING_S);
        return;
    }
    static const VillagerDoes ALL_DO[] = { VILLAGER_WALKS, VILLAGER_STANDS, VILLAGER_WORKS };
    for (int32_t i = 0; i < sim->villagers.count; i++) {
        sim->villagers.all[i].does = ALL_DO[key];
        sim->villagers.all[i].left_s = 60;
    }
}
