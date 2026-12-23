#include "check.h"

#include "scene.h"
#include "scene_list.h"

#define SETTLE_STEPS 300
#define MEAN_STEPS test_share(1200)

static const GroundCell PROBE = { 192, 256 }; /* 48 m, 64 m: awake around the scene's start */

static Vec2 mean_lean_over(Sim *sim, int32_t steps);
static int32_t ink_of_her(Scene *scene, bool in_grass, ViewOut *out);

/* the keys are those of the windtunnel, tested there: here, that the grass follows them */
TEST(meadow_grass_leans_further_in_a_stronger_wind_and_turns_with_it) {
    const SceneDef *meadow = scene_find("meadow");
    Sim sim;
    REQUIRE(meadow != NULL);
    REQUIRE(sim_init(&sim, &(SimConfig){ .seed = 7 }));
    meadow->setup(&sim);
    CHECK_NEAR(vec2_len(sim.wind.mean_mps), 6, 1e-3);
    const Vec2 breeze = mean_lean_over(&sim, MEAN_STEPS);
    CHECK(breeze.x > 0.1f && breeze.y > 0 && breeze.y < breeze.x);
    meadow->on_key(&sim, 0);
    const Vec2 strong = mean_lean_over(&sim, MEAN_STEPS);
    CHECK(vec2_len(strong) > 1.2f * vec2_len(breeze));
    meadow->on_key(&sim, 2);
    meadow->on_key(&sim, 2); /* a quarter to the left */
    const Vec2 turned = mean_lean_over(&sim, MEAN_STEPS);
    CHECK(turned.x < 0 && turned.y > 0.1f);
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

/* of the probe, after 5 s to get used to the wind */
static Vec2 mean_lean_over(Sim *sim, int32_t steps) {
    const Input idle = { 0 };
    Vec2 sum = { 0, 0 };
    for (int32_t i = 0; i < SETTLE_STEPS + steps; i++) {
        sim_step(sim, &idle);
        if (i >= SETTLE_STEPS) {
            sum = vec2_add(sum, grass_sway_at(&sim->grass, PROBE).lean_rad);
        }
    }
    return vec2_scale(sum, 1.0f / (float)steps);
}
