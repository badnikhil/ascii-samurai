/* Lanterns on a river of the island: they go where the water goes, round what stands in it, and
 * rain puts them out; and she sets one on it. */
#include "check.h"

#include <math.h>
#include <stdio.h>

#include "river_flow.h"
#include "scene.h"

typedef struct {
    Scene scene;
} River;

static bool river_setup(River *fixture) {
    const SceneConfig config = { .def = scene_find("lantern"),
                                 .sim = { .seed = 7 },
                                 .view = VIEW_WORLD,
                                 .cells_per_metre = 16 };
    return scene_init(&fixture->scene, &config);
}
static void river_teardown(River *fixture) {
    scene_shutdown(&fixture->scene);
}
FIXTURE(River, river_setup, river_teardown)

static float in_a_stone(const Sim *sim, const RiverLantern *l) {
    ColliderId near[4];
    const int32_t count =
        colliders_query_circle(&sim->colliders, (Vec2){ l->at.x, l->at.y }, 0.1f, near, 4);
    float deepest_m = 0;
    for (int32_t i = 0; i < count; i++) {
        const Shape *shape = &colliders_get(&sim->colliders, near[i])->shape;
        const ShapeGap gap = shape_footprint_gap(shape, (Vec2){ l->at.x, l->at.y });
        deepest_m = fmaxf(deepest_m, shape->z1 > l->at.z ? -gap.gap_m : 0);
    }
    return deepest_m;
}

TEST_F(River, lanterns_go_with_the_water_and_stay_on_it) {
    Sim *sim = &fixture->scene.sim;
    const Input still = input_neutral();
    const RiverLantern *first = &sim->lanterns.all[0];
    const Vec3 from = first->at;
    float with_m = 0, turned_rad = 0;
    for (int32_t i = 0; i < 40 * 60; i++) {
        const Vec3 was = first->at;
        sim_step(sim, &still);
        const Vec2 went = { first->at.x - was.x, first->at.y - was.y };
        const Vec2 flow = river_flow_near(&sim->terrain, (Vec2){ was.x, was.y });
        with_m += i % 20 ? 0 : 20 * vec2_dot(went, vec2_norm(flow));
        turned_rad += fabsf(first->turn_rad - first->prev_rad);
        CHECK(vec2_len(went) < 1.2f / 60);
        CHECK(in_a_stone(sim, first) == 0);
        float level_m;
        CHECK(river_depth_m(&sim->terrain, (Vec2){ first->at.x, first->at.y }, &level_m) > -0.02f);
        CHECK(i < 60 || fabsf(first->at.z - level_m) < 0.06f);
    }
    printf("    %.1f m with the water, turned by %.1f rad, from %.0f,%.0f to %.0f,%.0f\n",
           (double)with_m, (double)turned_rad, (double)from.x, (double)from.y, (double)first->at.x,
           (double)first->at.y);
    CHECK(with_m > 3);
    CHECK(turned_rad > 0.3f);
    CHECK(first->burns && first->glow == 1);
}

/* 10 mm an hour bring the 0.07 to 0.14 mm that it takes in 25 to 50 s */
TEST_F(River, rain_puts_them_out) {
    Sim *sim = &fixture->scene.sim;
    const Input still = input_neutral();
    sim_hold_rain(sim, 10);
    int32_t burnt_steps = 0;
    while (sim->lanterns.all[1].burns && burnt_steps < 120 * 60) {
        sim_step(sim, &still);
        burnt_steps++;
    }
    printf("    out after %.0f s\n", (double)burnt_steps / 60);
    CHECK(burnt_steps > 12 * 60 && burnt_steps < 100 * 60); /* it falls in curtains */
}

TEST_F(River, she_sets_one_on_the_water) {
    Sim *sim = &fixture->scene.sim;
    Input in = input_neutral();
    in.pressed[ACT_INTERACT] = in.held[ACT_INTERACT] = true;
    const uint32_t made = sim->lanterns.made;
    sim_step(sim, &in);
    CHECK(sim->lantern_hand.is_on);
    in = input_neutral();
    int32_t steps = 0;
    while (steps < 20 * 60 && sim->lantern_hand.is_on) {
        sim_step(sim, &in);
        steps++;
    }
    printf("    she is up again after %.1f s\n", (double)steps / 60);
    REQUIRE(sim->lanterns.made == made + 1);
    const RiverLantern *hers = &sim->lanterns.all[made];
    CHECK_INT(hers->state, LANTERN_AFLOAT);
    CHECK(hers->burns);
    CHECK(sim->kneel.state == KNEEL_NOT && steps < 20 * 60);
    const Vec3 her = sim_hero_motion(sim).pos;
    for (int32_t i = 0; i < 10 * 60; i++) {
        sim_step(sim, &in);
    }
    CHECK(hypotf(hers->at.x - her.x, hers->at.y - her.y) > 1.2f); /* it does not stay at the bank */
}

/* the water behind a stone holds it for a while, turning, and lets it go when it swings */
TEST_F(River, eddy_behind_a_stone_holds_one_and_lets_it_go) {
    Sim *sim = &fixture->scene.sim;
    const Input still = input_neutral();
    const Vec2 lee = { 348.0f, 372.1f };
    float level_m;
    river_depth_m(&sim->terrain, lee, &level_m);
    const int32_t nth = river_lantern_make(&sim->lanterns, (Vec3){ lee.x, lee.y, level_m }, 0);
    RiverLantern *caught = &sim->lanterns.all[nth];
    river_lantern_let_go(caught, (Vec2){ 0, 0 });
    int32_t steps = 0;
    while (steps < 90 * 60 && hypotf(caught->at.x - lee.x, caught->at.y - lee.y) < 1) {
        sim_step(sim, &still);
        steps++;
    }
    printf("    free after %.0f s\n", (double)steps / 60);
    CHECK(steps > 8 * 60 && steps < 90 * 60); /* the open river takes it a metre in 3 s */
}
