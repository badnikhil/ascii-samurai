#include "check.h"

#include "scene_list.h"

static const GroundCell PROBE = { 192, 256 }; /* 48 m, 64 m: awake around the scene's start */

static Vec2 lean_after(Sim *sim, int32_t steps);

/* what the keys 1, 2 and 3 promise in the legend */
TEST(meadow_keys_pluck_press_and_let_go_of_the_grass) {
    const SceneDef *meadow = scene_find("meadow");
    Sim sim;
    REQUIRE(meadow != NULL);
    REQUIRE(sim_init(&sim, &(SimConfig){ .seed = 7 }));
    meadow->setup(&sim);
    CHECK_NEAR(lean_after(&sim, 1).x, 0, 0);
    meadow->on_key(&sim, 0);
    const Vec2 plucked = lean_after(&sim, 1);
    CHECK(plucked.x > 0.4f && plucked.x < 0.5236f); /* on its way back from 30 degrees */
    CHECK_NEAR(plucked.y, 0, 0);
    CHECK_NEAR(lean_after(&sim, 600).x, 0, 0);
    meadow->on_key(&sim, 1);
    const Vec2 pressed = lean_after(&sim, 600);
    CHECK_NEAR(pressed.x, 1.1 * 0.70710678, 1e-5);
    CHECK_NEAR(pressed.y, 1.1 * 0.70710678, 1e-5);
    meadow->on_key(&sim, 2);
    CHECK_NEAR(vec2_len(lean_after(&sim, 600)), 0, 0);
    sim_shutdown(&sim);
}

static Vec2 lean_after(Sim *sim, int32_t steps) {
    const Input idle = { 0 };
    for (int32_t i = 0; i < steps; i++) {
        sim_step(sim, &idle);
    }
    return grass_sway_at(&sim->grass, PROBE).lean_rad;
}
