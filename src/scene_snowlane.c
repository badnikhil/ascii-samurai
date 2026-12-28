/* scene snowlane: the island with lanterns on posts beside the way from the village up to its torii.
 * For takes in the village of seed 7: another seed has its houses elsewhere. */
#include "scene_list.h"
#include "village_posts.h"

/* metres from the middle of the village */
static const LanternPost POSTS[] = {
    { .foot_m = { 7.59f, 20.78f }, .arm_rad = -0.6f },
    { .foot_m = { 6.70f, 12.15f }, .arm_rad = 2.7f },
    { .foot_m = { 2.39f, 10.45f }, .arm_rad = -0.5f },
};

static void setup(Sim *sim);

const SceneDef scene_snowlane = {
    .name = "snowlane",
    .summary = "the way through the village to the torii, with lanterns; for takes, seed 7",
    .ground = SIM_GROUND_ISLAND,
    .has_weather = true,
    .setup = setup,
    .places = { { "start", { ISLAND_HOME_X_M, ISLAND_HOME_Y_M } } },
};

static void setup(Sim *sim) {
    scene_island_land(sim); /* she is alone in these stories */
    const Vec2 middle = sim_land(sim).biomes->places[PLACE_VILLAGE].at_m;
    for (size_t i = 0; i < sizeof POSTS / sizeof POSTS[0]; i++) {
        LanternPost post = POSTS[i];
        post.foot_m = vec2_add(post.foot_m, middle);
        village_post_stand(&sim->village, post, &sim->terrain, &sim->colliders);
    }
}
