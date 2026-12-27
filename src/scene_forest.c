/* scene forest: the island again, with the places where its trees are to be judged. They are in
 * the forest on the island of the default seed; another seed has something else there. */
#include "scene_list.h"

const SceneDef scene_forest = {
    .name = "forest",
    .summary = "the island: inside its thick forest, at the edge of it, by a single tree",
    .ground = SIM_GROUND_ISLAND,
    .setup = scene_island_setup,
    .on_key = scene_wind_key,
    .key_names = SCENE_WIND_KEY_NAMES,
    .places = { { "inside", { 631.5f, 499.5f } },
                { "edge", { 600, 480 } },
                { "lone pine", { 308, 228 } },
                { "thickest", { 372, 732 } } },
};
