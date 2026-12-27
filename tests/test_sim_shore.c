#include <math.h>
#include <stddef.h>
#include <stdio.h>

#include "check.h"

#include "sim.h"
#include "sim_fixture.h"

/* faster than she is, so that the walks are short: at the settled speeds she loses to the slopes */
#define BRISK_PACE ((HeroPace){ 3, 6, 0, 0 })

static const Entity *add_hero_at_the_deep_water(Sim *sim);

FIXTURE(SmallSims, small_sims_setup, small_sims_teardown)

/* A beach that falls 0.25 m per metre to the east, the sea level at its x = 8 line. She stands 1.1
 * m deep at x = 12.4 and walks on along the shore when she also holds north. */
TEST_F(SmallSims, hero_wades_chest_deep_and_no_further) {
    Sim *sim = &fixture->sim;
    for (int32_t i = 0; i < SMALL_POSTS_X * SMALL_POSTS_Y; i++) {
        sim->terrain.height[i] = 2 - 0.25f * (float)(i % SMALL_POSTS_X);
    }
    terrain_update_height_bounds(&sim->terrain);
    sim->terrain.sea_level_m = 0;
    int32_t hero = add_hero_on_flat_ground(sim);
    Input east = { .move = { 1, 0 } }, north_east = { .move = { 1, 1 } };
    sim_set_hero_pace(sim, BRISK_PACE);
    step_n(sim, &east, 180);
    CHECK_NEAR(sim->world.ents[hero].pos.x, 12.4, 0.01);
    CHECK_NEAR(sim->world.ents[hero].pos.y, FLAT_Y_M, 0.0);
    step_n(sim, &north_east, 120);
    CHECK_NEAR(sim->world.ents[hero].pos.x, 12.4, 0.01);
    CHECK(sim->world.ents[hero].pos.y > FLAT_Y_M + 1);
}

/* The bed falls to the south by 0.2 and to the west by 0.1 m per metre, sea level at (10, 8).
 * Holding south alone she comes to 1.1 m of water at y = 2.5, then slides along it. Downhill at 0.2
 * she wants 0.705 of her 3 m/s; the part of that along the shore is left, 0.845 m/s east and 0.423
 * south. */
TEST_F(SmallSims, hero_slides_along_deep_water_with_one_key_held) {
    Sim *sim = &fixture->sim;
    for (int32_t i = 0; i < SMALL_POSTS_X * SMALL_POSTS_Y; i++) {
        float x_m = (float)(i % SMALL_POSTS_X), y_m = (float)(i / SMALL_POSTS_X);
        sim->terrain.height[i] = 0.2f * (y_m - 8) + 0.1f * (x_m - FLAT_X_M);
    }
    terrain_update_height_bounds(&sim->terrain);
    sim->terrain.sea_level_m = 0;
    int32_t hero = add_hero_on_flat_ground(sim);
    Input south = { .move = { 0, -1 } };
    sim_set_hero_pace(sim, BRISK_PACE);
    const Entity *her = &sim->world.ents[hero];
    int32_t steps = 0;
    while (steps++ < 600 && her->pos.x < FLAT_X_M + 0.5f) {
        step_n(sim, &south, 1);
        CHECK(her->pos.x < FLAT_X_M + 0.01f || her->pos.y < 2.51f); /* straight there */
    }
    const Vec3 slides_from = her->pos;
    CHECK_NEAR(slides_from.y, 2.5 - 0.25, 0.03);
    step_n(sim, &south, SIM_HZ);
    CHECK_NEAR(her->pos.x - slides_from.x, 0.845, 0.02);
    CHECK_NEAR(her->pos.y - slides_from.y, -0.423, 0.02);
}

/* The same beach, 1.1 m deep at x = 12.4. She holds north-east against the deep water and meets a
 * post out in it that turns her to the land (0.35 m out, so she touches it at 39 degrees and the
 * way round is open), then a wall from the land into the deep: she passes the one and stops at the
 * other. Never too deep, never in either, never faster than she walks. */
TEST_F(SmallSims, hero_slides_along_deep_water_and_what_stands_at_it) {
    Sim *sim = &fixture->sim;
    const Entity *hero = add_hero_at_the_deep_water(sim);
    const Shape post = shape_post((Vec3){ 12.75f, 6, -5 }, 0.15f, 10);
    const Shape wall = shape_wall((Vec3){ 14, 12, -5 }, (Vec2){ 3, 0.2f }, 10);
    colliders_add(&sim->colliders, &post, &SURFACE_WOOD);
    colliders_add(&sim->colliders, &wall, &SURFACE_WOOD);
    float deepest_x = 0, nearest_m = 1, fastest_m = 0;
    for (int32_t i = 0; i < 12 * SIM_HZ; i++) {
        sim_step(sim, &(Input){ .move = { 1, 1 } });
        const Vec2 at = { hero->pos.x, hero->pos.y };
        deepest_x = fmaxf(deepest_x, at.x);
        nearest_m = fminf(nearest_m, shape_footprint_gap(&post, at).gap_m - BODY_RADIUS_M);
        nearest_m = fminf(nearest_m, shape_footprint_gap(&wall, at).gap_m - BODY_RADIUS_M);
        fastest_m = fmaxf(fastest_m, hypotf(at.x - hero->prev.x, at.y - hero->prev.y));
        /* along the shore: what she keeps is the speed north, 0.764 of 3 m/s down that slope */
        if (i == 3 * SIM_HZ / 2) {
            CHECK_NEAR(hero->vel.x, 0, 0.05);
            CHECK_NEAR(hero->vel.y, 0.764f * 3 / sqrtf(2), 0.05);
        }
    }
    CHECK_NEAR(deepest_x, 12.4, 0.01);
    CHECK_NEAR(nearest_m, 0, 1e-3);
    CHECK(fastest_m <= 3 * SIM_DT_S * 1.002f);
    CHECK_NEAR(hero->pos.y, 11.8f - BODY_RADIUS_M, 0.02);
}

/* The post 0.05 m out is met at 84 degrees: sliding would lead out into the deep. She stands still
 * between the two, and goes on when she turns to the land. */
TEST_F(SmallSims, hero_stands_still_where_a_post_and_deep_water_close_the_way) {
    Sim *sim = &fixture->sim;
    const Entity *hero = add_hero_at_the_deep_water(sim);
    const Shape post = shape_post((Vec3){ 12.45f, 6, -5 }, 0.15f, 10);
    colliders_add(&sim->colliders, &post, &SURFACE_WOOD);
    step_n(sim, &(Input){ .move = { 1, 1 } }, 5 * SIM_HZ);
    const Vec3 stands = hero->pos;
    CHECK_NEAR(stands.y, 6 - sqrtf(0.45f * 0.45f - 0.05f * 0.05f), 0.01);
    step_n(sim, &(Input){ .move = { 1, 1 } }, SIM_HZ);
    CHECK_NEAR(hero->pos.x, stands.x, 1e-3);
    CHECK_NEAR(hero->pos.y, stands.y, 1e-3);
    step_n(sim, &(Input){ .move = { -1, 0 } }, SIM_HZ);
    step_n(sim, &(Input){ .move = { 0, 1 } }, 2 * SIM_HZ);
    CHECK(hero->pos.y > 7);
}

/* Set down where the water is 2 m too deep, the nearest place to stand is 8 m up the bed: she is
 * not thrown there but goes there, as fast as she walks and whichever way she wants to. */
TEST_F(SmallSims, a_hero_set_down_in_the_deep_is_not_thrown_ashore) {
    Sim *sim = &fixture->sim;
    for (int32_t i = 0; i < SMALL_POSTS_X * SMALL_POSTS_Y; i++) {
        sim->terrain.height[i] = -3.1f - 0.25f * ((float)(i % SMALL_POSTS_X) - FLAT_X_M);
    }
    terrain_update_height_bounds(&sim->terrain);
    sim->terrain.sea_level_m = 0;
    const Entity *hero = &sim->world.ents[add_hero_on_flat_ground(sim)];
    float farthest_m = 0;
    for (int32_t i = 0; i < 10 * SIM_HZ; i++) {
        sim_step(sim, &(Input){ .move = { 1, 0 } });
        farthest_m = fmaxf(farthest_m, fabsf(hero->pos.x - hero->prev.x));
    }
    CHECK(hero->pos.x < FLAT_X_M - 0.1f);
    CHECK(farthest_m < HERO_WALK_MPS * SIM_DT_S);
    CHECK_NEAR(hero->pos.y, FLAT_Y_M, 0);
}

/* the bed falls 0.25 m per metre to the east from the sea's edge at x = 8; she is at (12, 2) */
static const Entity *add_hero_at_the_deep_water(Sim *sim) {
    for (int32_t i = 0; i < SMALL_POSTS_X * SMALL_POSTS_Y; i++) {
        sim->terrain.height[i] = 2 - 0.25f * (float)(i % SMALL_POSTS_X);
    }
    terrain_update_height_bounds(&sim->terrain);
    sim->terrain.sea_level_m = 0;
    const Entity *hero = &sim->world.ents[add_hero_on_flat_ground(sim)];
    sim_place_hero(sim, (Vec2){ 12, 2 });
    sim_set_hero_pace(sim, BRISK_PACE);
    return hero;
}
