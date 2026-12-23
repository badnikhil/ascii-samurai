#include "check.h"

#include "scene.h"
#include "scene_list.h"

static const GroundCell PROBE = { 192, 256 }; /* 48 m, 64 m: awake around the scene's start */

static Vec2 lean_after(Sim *sim, int32_t steps);
static int32_t ink_of_her(Scene *scene, bool in_grass, ViewOut *out);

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

/* she has a grid of her own over the blades', and they must still be in front of her legs */
TEST(tall_grass_hides_a_part_of_her_in_both_views) {
    Scene scene;
    ViewOut out;
    const SceneConfig config = { scene_find("meadow"), { .seed = 7 }, VIEW_TOPDOWN, 16 };
    REQUIRE(scene_init(&scene, &config));
    REQUIRE(view_out_init(&out, 320, 90));
    sim_place_hero(&scene.sim, scene.def->places[1].at_m); /* the tall grass */
    for (int32_t view = 0; view < VIEW_KIND_COUNT; view++) {
        scene.view = (ViewKind)view;
        camera_come_to_rest(&scene.camera, scene.view, 0);
        const int32_t whole = ink_of_her(&scene, false, &out);
        const int32_t seen = ink_of_her(&scene, true, &out);
        CHECK(seen < whole * 97 / 100);
        CHECK(seen > whole * 60 / 100); /* but no more than her legs */
    }
    view_out_free(&out);
    scene_shutdown(&scene);
}

static int32_t ink_of_her(Scene *scene, bool in_grass, ViewOut *out) {
    scene->sim.grass.is_sown = in_grass;
    scene_draw(scene, 1, out);
    int32_t ink = 0;
    for (int32_t i = 0; i < out->hero.cols * out->hero.rows; i++) {
        ink += out->hero.cells[i].glyph != GLYPH_NONE;
    }
    return ink;
}

static Vec2 lean_after(Sim *sim, int32_t steps) {
    const Input idle = { 0 };
    for (int32_t i = 0; i < steps; i++) {
        sim_step(sim, &idle);
    }
    return grass_sway_at(&sim->grass, PROBE).lean_rad;
}
