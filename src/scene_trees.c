/* scene trees: one tree of each kind on level ground in a breeze, which the keys change. */
#include <stdio.h>

#include "grass_sow.h"
#include "scene_list.h"

#define ROW_X_M 42.0f /* the first one, and from each to the next: across the picture */
#define ROW_Y_M 70.0f
#define NEXT_X_M 12.1f
#define NEXT_Y_M (-7.0f)
#define TREES_SEED 5u
/* behind it and to its left: there the crown is in the middle of the picture */
#define BEHIND_IT(i) { ROW_X_M + (i) * NEXT_X_M - 0.8f, ROW_Y_M + (i) * NEXT_Y_M + 4.6f }

static void setup(Sim *sim);

const SceneDef scene_trees = {
    .name = "trees",
    .summary = "a pine, a cedar, a maple and a cherry, each alone, in the wind",
    .setup = setup,
    .places = { { "pine", BEHIND_IT(0) },
                { "cedar", BEHIND_IT(1) },
                { "maple", BEHIND_IT(2) },
                { "cherry", BEHIND_IT(3) } },
    .on_key = scene_wind_key,
    .key_names = SCENE_WIND_KEY_NAMES,
};

static void setup(Sim *sim) {
    grass_sow(&sim->grass, sim_land(sim));
    for (int32_t kind = 0; kind < TREE_KINDS; kind++) {
        const Vec2 at = { ROW_X_M + (float)kind * NEXT_X_M, ROW_Y_M + (float)kind * NEXT_Y_M };
        const Tree tree =
            tree_grown((TreeSort){ (TreeKind)kind, 0.6f, TREES_SEED + (uint32_t)kind },
                       (Vec3){ at.x, at.y, 0 });
        trees_add(&sim->trees, &tree);
    }
    if (!trees_settle(&sim->trees, &sim->colliders)) {
        fprintf(stderr, "scene trees: not every tree is solid\n");
    }
    wind_set_mean(&sim->wind, SCENE_START_WIND_MPS);
}
