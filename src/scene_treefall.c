/* scene treefall: a few trees in the open to be felled, in spring by a low sun. The young cherry
 * and the pine fall to one true cut; the thick maple takes several, which deepen a notch. */
#include <stdio.h>

#include "grass_sow.h"
#include "scene_list.h"

#define SPRING_DAY 95
#define LOW_SUN_S (16.8 * 3600)
#define GRASS_CM 12
#define BEFORE_IT_M 1.0f /* she stands so far west of the trunk, and looks east */
#define TREES 6

static const Tree STAND[TREES] = {
    { { 64.0f, 64.0f, 0 }, 6.4f, 0.070f, 1.60f, 2.40f, 41, TREE_CHERRY, .leans_m = { 1.3f, 0.5f } },
    { { 76.0f, 68.0f, 0 }, 6.8f, 0.070f, 1.50f, 2.30f, 12, TREE_PINE, .leans_m = { 0, 0 } },
    { { 54.0f, 71.0f, 0 }, 7.2f, 0.110f, 2.60f, 2.30f, 34, TREE_MAPLE, .leans_m = { 0, 0 } },
    { { 88.0f, 71.0f, 0 }, 5.0f, 0.060f, 1.60f, 1.70f, 77, TREE_CHERRY, .leans_m = { 0, 0 } },
    { { 60.0f, 80.0f, 0 }, 5.9f, 0.068f, 1.80f, 1.80f, 93, TREE_CHERRY, .leans_m = { 0, 0 } },
    { { 82.0f, 80.0f, 0 }, 8.5f, 0.095f, 1.90f, 2.60f, 15, TREE_PINE, .leans_m = { 0, 0 } },
};

static void setup(Sim *sim);

const SceneDef scene_treefall = {
    .name = "treefall",
    .summary = "young trees in a meadow, to be felled: J cuts; best with --view world",
    .setup = setup,
    .places = { { "before the young cherry", { 64.0f - BEFORE_IT_M, 64.0f } },
                { "before the pine", { 76.0f - BEFORE_IT_M, 68.0f } },
                { "before the maple", { 54.0f - BEFORE_IT_M, 71.0f } } },
    .seen_from = { 14, 9, 12 },
    .on_key = scene_wind_key,
    .key_names = SCENE_WIND_KEY_NAMES,
};

static void setup(Sim *sim) {
    grass_sow(&sim->grass, sim_land(sim));
    Grass *grass = &sim->grass;
    for (int32_t i = 0; i < grass->grid->cols * grass->grid->rows; i++) {
        if (grass->length_cm[i] > GRASS_CM) { /* low, or it hides what lies */
            grass->length_cm[i] = grass->max_length_cm[i] = GRASS_CM;
        }
    }
    grass_fields_changed(grass);
    for (int32_t i = 0; i < TREES; i++) {
        Tree tree = STAND[i];
        tree.foot.z = terrain_height(&sim->terrain, tree.foot.x, tree.foot.y);
        trees_add(&sim->trees, &tree);
    }
    if (!trees_settle(&sim->trees, &sim->colliders)) {
        fprintf(stderr, "scene treefall: not every tree is solid\n");
    }
    sim->hero_has_hat = true;
    wind_set_mean(&sim->wind, (Vec2){ 1.6f, 0.4f });
    sim_set_calendar(sim, SPRING_DAY, LOW_SUN_S);
}
