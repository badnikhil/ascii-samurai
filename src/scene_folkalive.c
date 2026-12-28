/* scene folkalive: the street of the village on a morning, and six of its people who pass each other
 * on it, everybody at a pace of his own. For the take of that name and to look at how they move:
 * seed 7, another seed has its houses elsewhere. */
#include "scene_list.h"
#include "sim_grass_fire.h"

#define DAY 172
#define HOUR 7.6
#define PASSES_S 14.0f /* so long nobody stops by himself */
#define WAY_POINTS 4
#define FIRE_M { 3.4f, 7.3f } /* from the middle too: before the lantern at the fence */

typedef struct {
    VillagerKind kind;
    Vec2 way_m[WAY_POINTS]; /* from the middle of the village; he sets out from the first */
} Passer;

static const Passer PASSERS[] = {
    { VILLAGER_WOMAN, { { 0.2f, 8.6f }, { -0.3f, 3.0f }, { -0.6f, -4.0f }, { 1.0f, -14.0f } } },
    { VILLAGER_FARMER, { { 0.9f, -6.5f }, { 0.6f, -1.0f }, { 1.4f, 6.0f }, { 4.0f, 15.0f } } },
    { VILLAGER_CHILD, { { 1.2f, 9.4f }, { 0.9f, 4.0f }, { 0.6f, -4.0f }, { 3.0f, -14.0f } } },
    { VILLAGER_ELDER, { { -1.4f, -3.4f }, { -1.5f, 1.0f }, { -1.2f, 6.0f }, { 2.0f, 13.0f } } },
    { VILLAGER_BROAD, { { -1.0f, 10.6f }, { -1.4f, 5.0f }, { -1.7f, -4.0f }, { -2.0f, -12.0f } } },
    { VILLAGER_GRANDMOTHER, { { -2.4f, 1.6f }, { -2.4f, 0 }, { -2.4f, -4.0f }, { 0, -12.0f } } },
};
#define PASSER_COUNT ((int32_t)(sizeof PASSERS / sizeof PASSERS[0]))

static void setup(Sim *sim);
static void on_key(Sim *sim, int32_t key);

const SceneDef scene_folkalive = {
    .name = "folkalive",
    .summary = "a morning on the village street, six people pass; B bows; for takes, seed 7",
    .ground = SIM_GROUND_ISLAND,
    .setup = setup,
    .places = { { "the street", { 541.6f, 386.6f } } },
    .on_key = on_key,
    .key_names = { "the grass by the lantern burns" },
};

static void setup(Sim *sim) {
    static Vec2 ways_m[PASSER_COUNT][WAY_POINTS]; /* in the world; their paths borrow them */
    scene_island_land(sim);
    sim_people_village(sim, 0); /* its lanterns and ways; those who live there are not at home */
    sim_set_calendar(sim, DAY, HOUR * CLOCK_HOUR_S);
    wind_set_mean(&sim->wind, SCENE_START_WIND_MPS);
    const Vec2 middle = sim_land(sim).biomes->places[PLACE_VILLAGE].at_m;
    for (int32_t i = 0; i < PASSER_COUNT; i++) {
        for (int32_t k = 0; k < WAY_POINTS; k++) {
            ways_m[i][k] = vec2_add(PASSERS[i].way_m[k], middle);
        }
        const Vec2 to = vec2_sub(ways_m[i][1], ways_m[i][0]);
        const VillagerSpawn one = { .kind = PASSERS[i].kind,
                                    .at_m = ways_m[i][0],
                                    .heading_rad = atan2f(to.y, to.x),
                                    .path = { ways_m[i], WAY_POINTS } };
        if (!sim_add_villager(sim, &one)) {
            return;
        }
        Villager *v = &sim->villagers.all[sim->villagers.count - 1];
        v->does = VILLAGER_WALKS;
        v->left_s = PASSES_S;
        v->next = v->along = 1; /* down the way he was given */
    }
}

static void on_key(Sim *sim, int32_t key) {
    if (key == 0) {
        const Vec2 middle = sim_land(sim).biomes->places[PLACE_VILLAGE].at_m;
        (void)sim_light_grass(sim, vec2_add(middle, (Vec2)FIRE_M), true); /* it may burn already */
    }
}
