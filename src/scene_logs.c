/* scene logs: slender cedars on the steep bank of a river of the island, to be felled and cut into
 * logs. The first falls along the bank: what is cut off it rolls down into the water and drifts
 * away. Deer graze on the other bank. */
#include <stdio.h>

#include "grass_sow.h"
#include "scene_list.h"

#define SUMMER_DAY 172
#define EVENING_S (18.6 * 3600)
#define GRASS_CM 12
#define HERD_AT_M { 343.0f, 380.0f }
#define HERD 4

/* the first leans the way the bank goes */
static const Tree STAND[] = {
    { { 347.0f, 365.3f, 0 }, 8.0f, 0.070f, 0.95f, 4.1f, 21, TREE_CEDAR, .leans_m = { 0.9f, 0.6f } },
    { { 344.2f, 362.0f, 0 }, 9.5f, 0.085f, 1.10f, 4.4f, 35, TREE_CEDAR, .leans_m = { 0, 0 } },
    { { 350.4f, 361.6f, 0 }, 8.6f, 0.075f, 1.00f, 4.0f, 52, TREE_CEDAR, .leans_m = { 0, 0 } },
    { { 356.0f, 364.4f, 0 }, 9.0f, 0.080f, 1.05f, 4.2f, 68, TREE_CEDAR, .leans_m = { 0, 0 } },
    { { 340.6f, 364.0f, 0 }, 6.8f, 0.072f, 1.60f, 2.3f, 12, TREE_PINE, .leans_m = { 0, 0 } },
    { { 349.6f, 379.4f, 0 }, 7.4f, 0.110f, 2.40f, 2.3f, 34, TREE_MAPLE, .leans_m = { 0, 0 } },
};

static const Vec2 START = { 346.0f, 365.3f };

static void setup(Sim *sim);
static void placed(Sim *sim);

const SceneDef scene_logs = {
    .name = "logs",
    .summary = "cedars on a river bank: J fells one, J again cuts it into logs, and they roll",
    .ground = SIM_GROUND_ISLAND,
    .setup = setup,
    .placed = placed,
    .places = { { "home", { ISLAND_HOME_X_M, ISLAND_HOME_Y_M } },
                { "before the cedar on the bank", { 346.0f, 365.3f } },
                { "before the maple", { 348.4f, 379.4f } } },
    .seen_from = { 60, 30, 13 },
    .on_key = scene_wind_key,
    .key_names = SCENE_WIND_KEY_NAMES,
};

static void setup(Sim *sim) {
    sim_set_calendar(sim, SUMMER_DAY, EVENING_S);
    grass_sow(&sim->grass, sim_land(sim));
    Grass *grass = &sim->grass;
    for (int32_t i = 0; i < grass->grid->cols * grass->grid->rows; i++) {
        if (grass->length_cm[i] > GRASS_CM) { /* low, or it hides what lies */
            grass->length_cm[i] = grass->max_length_cm[i] = GRASS_CM;
        }
    }
    grass_fields_changed(grass);
    for (size_t i = 0; i < sizeof STAND / sizeof STAND[0]; i++) {
        Tree tree = STAND[i];
        tree.foot.z = terrain_height(&sim->terrain, tree.foot.x, tree.foot.y);
        trees_add(&sim->trees, &tree);
    }
    if (!trees_settle(&sim->trees, &sim->colliders)) {
        fprintf(stderr, "scene logs: not every tree is solid\n");
    }
    sim->archery.is_worn = true;
    wind_set_mean(&sim->wind, (Vec2){ 1.2f, 0.4f });
    deer_settle(&sim->deer, &sim->bodies, sim_land(sim), (Vec2)HERD_AT_M, HERD);
}

/* a place in the bed of a river, as this bank is one, cannot be the first: see biomes_start */
static void placed(Sim *sim) {
    sim_place_hero(sim, START);
}
