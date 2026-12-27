/* The water knocker against the statics and the balance of water of what it is made of, and in the
 * garden, where she stops it with her hand. */
#include "check.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include "lane_set.h"
#include "scene.h"
#include "water_knocker.h"

#define STEP_S (1.0f / 60)
#define LONG_STEPS (60 * 60)

static WaterKnocker stands(void) {
    WaterKnocker knocker;
    water_knocker_set_up(&knocker, (Vec3){ 3, 5, 1 }, (Vec2){ 3, -4 }, 0.95f);
    return knocker;
}

/* steps until the tail falls on the stone from its whole way; at most LONG_STEPS */
static int32_t until_knock(WaterKnocker *knocker, const KnockerAround *around) {
    for (int32_t i = 1; i <= LONG_STEPS; i++) {
        water_knocker_step(knocker, around, STEP_S);
        if (knocker->stone.mps > 1) {
            return i;
        }
    }
    return LONG_STEPS;
}

/* By hand: it tips when 1 kg at 10 cm behind the axle is outweighed. In a hollow 6 cm across that
 * leans 0.42, whose wall is 8 cm behind it, this takes 1.01 kg, and at 0.14 kg/s some seven seconds.
 */
TEST(tube_tips_when_the_water_outweighs_its_tail) {
    WaterKnocker knocker = stands();
    const KnockerAround dry = { 0 };
    float lifts_kg = 0;
    until_knock(&knocker, &dry);
    const float left_kg = knocker.water_kg;
    int32_t steps = 0;
    while (steps < LONG_STEPS && lifts_kg == 0) {
        water_knocker_step(&knocker, &dry, STEP_S);
        steps++;
        const bool is_full = knocker.water_kg > 0.6f;
        lifts_kg = is_full && knocker.turn_rad < KNOCKER_REST_RAD ? knocker.water_kg : 0;
    }
    CHECK_NEAR(lifts_kg, 1.01f, 0.02f);
    CHECK_NEAR((float)steps * STEP_S, (lifts_kg - left_kg) / 0.14f, 0.1f);
}

/* only the weights and the stream make its rhythm: rain swells the stream */
TEST(knocker_keeps_its_rhythm_and_is_quicker_in_rain) {
    WaterKnocker in_dry = stands(), in_rain = stands();
    const KnockerAround dry = { 0 }, rain = { .rain_mm_h = 8 };
    until_knock(&in_dry, &dry);
    until_knock(&in_rain, &rain);
    const int32_t one = until_knock(&in_dry, &dry), two = until_knock(&in_dry, &dry);
    const int32_t wet = until_knock(&in_rain, &rain);
    printf("    a knock every %.2f s, in rain %.2f s\n", (double)((float)one * STEP_S),
           (double)((float)wet * STEP_S));
    CHECK(abs(one - two) <= 2);
    CHECK_NEAR((float)one * STEP_S, 8, 0.7f);
    CHECK_NEAR(in_rain.stream_kgps, 0.238f, 1e-4f); /* 0.7 more, at half of the most */
    CHECK((float)wet > (float)one / 1.7f && (float)wet < 0.75f * (float)one);
}

/* 0.32 of its speed comes back, and gravity brings it down again as fast as it rose */
TEST(second_knock_follows_softer) {
    WaterKnocker knocker = stands();
    const KnockerAround dry = { 0 };
    until_knock(&knocker, &dry);
    const float first_mps = knocker.stone.mps;
    float second_mps = 0;
    for (int32_t i = 0; i < 40 && second_mps == 0; i++) {
        water_knocker_step(&knocker, &dry, STEP_S);
        CHECK(knocker.turn_rad <= KNOCKER_REST_RAD);
        second_mps = knocker.stone.mps;
    }
    CHECK_NEAR(second_mps, 0.32f * first_mps, 0.03f);
}

TEST(no_water_of_the_knocker_is_lost) {
    WaterKnocker knocker = stands();
    const KnockerAround dry = { 0 };
    double came_kg = (double)knocker.water_kg, landed_kg = 0;
    for (int32_t i = 0; i < 40 * 60; i++) {
        water_knocker_step(&knocker, &dry, STEP_S);
        came_kg += (double)(knocker.stream_kgps * STEP_S);
        landed_kg += (double)knocker.landed_kg;
    }
    double under_way_kg = (double)knocker.at_lip_kg;
    for (int32_t i = 0; i < KNOCKER_DROPS; i++) {
        const KnockerDrop *drop = &knocker.drops[i];
        under_way_kg += (double)(drop->kg > 0.001f ? drop->kg : 0); /* else it is spray */
    }
    CHECK(landed_kg > 2);
    CHECK_NEAR(landed_kg + under_way_kg + (double)knocker.water_kg, came_kg, 0.002);
}

TEST(hand_on_the_tube_keeps_it_still_and_it_runs_over) {
    WaterKnocker knocker = stands();
    const KnockerAround dry = { 0 }, held = { .is_held = true, .held_m = 0.28f };
    until_knock(&knocker, &dry);
    for (int32_t i = 0; i < 30 * 60; i++) {
        water_knocker_step(&knocker, &held, STEP_S);
        CHECK(i < 60 || knocker.stone.mps == 0);
    }
    CHECK_NEAR(knocker.turn_rad, KNOCKER_REST_RAD, 0.06f);
    /* over a sharp lip 6 cm broad 0.14 kg/s stands a centimetre high: a weir */
    const float over_kg = knocker.water_kg - knocker_holds_kg(knocker.turn_rad);
    CHECK(over_kg > 0.03f && over_kg < 0.25f);
    CHECK(until_knock(&knocker, &dry) < 3 * 60); /* let go of, it tips at once */
}

/* the blade lies still across the tail, 4 cm over where it lies on the stone */
TEST(blade_across_its_tail_stops_the_tube) {
    WaterKnocker knocker = stands();
    const KnockerAround dry = { 0 };
    const Vec3 at = knocker_place(&knocker, KNOCKER_REST_RAD, -0.4f, KNOCKER_RADIUS_M + 0.04f);
    const Vec3 beside = { 0.4f * 0.8f, 0.4f * 0.6f, 0 };
    const Vec3 a = vec3_sub(at, beside), b = vec3_add(at, beside);
    const KnockerRod blade = { { a, b }, { a, b } };
    const KnockerAround barred = { .rod = &blade };
    until_knock(&knocker, &dry);
    for (int32_t i = 0; i < 20 * 60; i++) {
        water_knocker_step(&knocker, &barred, STEP_S);
        CHECK(knocker.turn_rad > KNOCKER_REST_RAD - 0.12f); /* 4 cm at 40 */
    }
    CHECK(knocker.turn_rad < KNOCKER_REST_RAD - 0.08f);
    CHECK(until_knock(&knocker, &dry) < 3 * 60);
}

TEST(she_stops_the_knocker_of_the_garden_with_her_hand) {
    Scene scene;
    const SceneConfig config = { .def = scene_find("knocker"),
                                 .sim = { .seed = 7 },
                                 .view = VIEW_WORLD,
                                 .cells_per_metre = 16 };
    REQUIRE(scene_init(&scene, &config));
    Sim *sim = &scene.sim;
    sim_place_hero(sim, scene.def->places[1].at_m);
    Input in = input_neutral();
    in.move = (Vec2){ -0.57f, -0.82f }; /* one short step towards it: she faces it now */
    sim_step(sim, &in);
    in.move = (Vec2){ 0, 0 };
    in.held[ACT_INTERACT] = true;
    for (int32_t i = 0; i < 25 * 60; i++) {
        sim_step(sim, &in);
        CHECK(i < 90 || sim->knocker_hand.is_on);
        CHECK(i < 90 || sim->knocker.stone.mps == 0);
    }
    in.held[ACT_INTERACT] = false;
    int32_t steps = 0;
    while (steps < 5 * 60 && sim->knocker.stone.mps == 0) {
        sim_step(sim, &in);
        steps++;
    }
    CHECK(steps < 5 * 60);
    CHECK(sim->knocker_hand.reach == 0);
    scene_shutdown(&scene);
}
