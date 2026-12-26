/* scene leaves: the garden of the lane under maples in late autumn, in a gusty wind and a low sun:
 * leaves fall, gather at the fence and round the stones, and float on the pond. A cherry stands
 * upwind for the spring. */
#include <stdio.h>

#include "lane_set.h"
#include "scene_list.h"

#define AUTUMN_DAY 328
#define LOW_SUN_S (15.1 * 3600)
#define CHERRY_DAY 98
#define MORNING_S (9.0 * 3600)
#define GUSTY_MPS { 5.3f, -3.2f } /* from left to right in the picture */
#define MOSS_CM 7
#define TREES 5

static void setup(Sim *sim);
static void on_key(Sim *sim, int32_t key);

const SceneDef scene_leaves = {
    .name = "leaves",
    .summary = "maples by the lane in autumn wind, leaves on the pond; best with --view world",
    .setup = setup,
    .places = { { "between the trees", { 63.2f, 58.4f } },
                { "in the golden drift", { 59.9f, 57.9f } },
                { "at the pond", { 65.2f, 64.4f } } },
    .on_key = on_key,
    .key_names = { "stronger wind", "weaker", "cherry blossom", "autumn" },
    .dress = lane_dress,
};

static void setup(Sim *sim) {
    static const struct {
        Vec2 at_m; /* from the middle of the lane */
        TreeSort sort;
    } STAND[TREES] = { { { 4.3f, -5.1f }, { TREE_MAPLE, 0.6f, 34 } },
                       { { -4.0f, -4.9f }, { TREE_CHERRY, 0.7f, 5 } },
                       { { -8.6f, -7.0f }, { TREE_MAPLE, 0.7f, 21 } },
                       { { -7.55f, 2.35f }, { TREE_MAPLE, 0.7f, 8 } },
                       { { 9.6f, -1.8f }, { TREE_MAPLE, 0.5f, 13 } } };
    const Vec2 lane = LANE_AT_M;
    scene_find("lane")->setup(sim);
    for (int32_t i = 0; i < TREES; i++) {
        const Vec2 at = vec2_add(lane, STAND[i].at_m);
        const Vec3 foot = { at.x, at.y, terrain_height(&sim->terrain, at.x, at.y) };
        const Tree tree = tree_grown(STAND[i].sort, foot);
        trees_add(&sim->trees, &tree);
    }
    if (!trees_settle(&sim->trees, &sim->colliders)) {
        fprintf(stderr, "scene leaves: not every tree is solid\n");
    }
    Grass *grass = &sim->grass;
    for (int32_t i = 0; i < grass->grid->cols * grass->grid->rows; i++) {
        if (grass->length_cm[i] > MOSS_CM) { /* a garden that is kept */
            grass->length_cm[i] = grass->max_length_cm[i] = MOSS_CM;
        }
    }
    grass_fields_changed(grass);
    sim->hero_has_hat = true;
    wind_set_mean(&sim->wind, (Vec2)GUSTY_MPS);
    sim_set_calendar(sim, AUTUMN_DAY, LOW_SUN_S);
}

static void on_key(Sim *sim, int32_t key) {
    if (key < 2) {
        scene_wind_key(sim, key);
    } else {
        sim_set_calendar(sim, key == 2 ? CHERRY_DAY : AUTUMN_DAY, key == 2 ? MORNING_S : LOW_SUN_S);
    }
}
