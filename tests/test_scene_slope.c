#include "check.h"

#include <math.h>

#include "hud.h"
#include "scene.h"
#include "scene_panel.h"

static float northward_mps(Scene *scene, int32_t place);

/* F5 to F8: each stands on the level at the foot of its ramp, 10 degrees steeper than the last */
TEST(slope_places_stand_before_ramps_of_10_20_30_and_40_degrees) {
    Scene scene;
    const SceneConfig config = { scene_find("slope"), { .seed = 1 }, VIEW_TOPDOWN, 16 };
    REQUIRE(scene_init(&scene, &config));
    CHECK_NEAR(scene.sim.terrain.max_height_m, 15, 0); /* or the view from above leaves holes */
    for (int32_t i = 0; i < SCENE_PLACES; i++) {
        const Vec2 at = scene.def->places[i].at_m;
        CHECK_NEAR(terrain_height(&scene.sim.terrain, at.x, at.y), 0, 0);
        const float rise = terrain_slope(&scene.sim.terrain, at.x, at.y + 6, (Vec2){ 0, 1 });
        CHECK_NEAR(atanf(rise) * 180 / PI_F, 10 * (i + 1), 1e-3);
    }
    scene_shutdown(&scene);
}

/* walking north for 6 s: the steeper the slower, and up the last not at all */
TEST(slope_ramps_slow_her_and_the_last_throws_her_back) {
    Scene scene;
    const SceneConfig config = { scene_find("slope"), { .seed = 1 }, VIEW_SIDE, 16 };
    REQUIRE(scene_init(&scene, &config));
    CHECK_NEAR(northward_mps(&scene, 0), 0.539 * 1.35, 0.01);
    HudInfo info = { 0 };
    scene_panel_info(&scene, &info);
    CHECK_NEAR(info.hero_mps, 0.539 * 1.35, 0.01); /* the panel tells the same */
    CHECK_NEAR(northward_mps(&scene, 1), 0.280 * 1.35, 0.01);
    CHECK_NEAR(northward_mps(&scene, 2), 0.133 * 1.35, 0.01);
    CHECK(northward_mps(&scene, 3) < 0.1f);
    scene_shutdown(&scene);
}

TEST(slope_key_1_hits_her_with_a_stone) {
    Scene scene;
    const SceneConfig config = { scene_find("slope"), { .seed = 1 }, VIEW_TOPDOWN, 16 };
    REQUIRE(scene_init(&scene, &config));
    const float stood_m = sim_hero_motion(&scene.sim).pos.x;
    scene.def->on_key(&scene.sim, 0);
    for (int32_t i = 0; i < SIM_HZ; i++) {
        scene_step(&scene, &(Input){ 0 });
    }
    CHECK(sim_hero_motion(&scene.sim).pos.x > stood_m + 0.005f);
    scene_shutdown(&scene);
}

static float northward_mps(Scene *scene, int32_t place) {
    sim_place_hero(&scene->sim, scene->def->places[place].at_m);
    for (int32_t i = 0; i < 6 * SIM_HZ; i++) {
        scene_step(scene, &(Input){ .move = { 0, 1 } });
    }
    return sim_hero_motion(&scene->sim).vel.y;
}
