/* scene snowlane: the island with lanterns on posts beside the way from the village up to its torii.
 * For takes in the village of seed 7: another seed has its houses elsewhere. */
#include "scene_list.h"

/* metres from the middle of the village */
static const LanternPost POSTS[] = {
    { { 7.59f, 20.78f }, -0.6f },
    { { 6.70f, 12.15f }, 2.7f },
    { { 2.39f, 10.45f }, -0.5f },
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
    Village *village = &sim->village;
    const Vec2 middle = sim_land(sim).biomes->places[PLACE_VILLAGE].at_m;
    for (size_t i = 0; i < sizeof POSTS / sizeof POSTS[0]; i++) {
        LanternPost post = POSTS[i];
        post.foot_m = vec2_add(post.foot_m, middle);
        village->posts[village->post_count++] = post;
        const float ground_m = terrain_height(&sim->terrain, post.foot_m.x, post.foot_m.y);
        const Shape pole = shape_post((Vec3){ post.foot_m.x, post.foot_m.y, ground_m },
                                      VILLAGE_POST_HALF_M, VILLAGE_POST_UP_M);
        colliders_add(&sim->colliders, &pole, &SURFACE_WOOD);
    }
}
