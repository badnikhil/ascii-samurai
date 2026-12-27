#include <math.h>
#include <stddef.h>
#include <stdio.h>

#include "check.h"

#include "sim.h"
#include "sim_fixture.h"

#define ARM_M (BODY_RADIUS_M + STONE_RADIUS_M + 0.01f) /* where a thrown stone leaves her */

FIXTURE(SmallSims, small_sims_setup, small_sims_teardown)

/* on the step the key is let go, along the aim and as hard as it was charged */
TEST_F(SmallSims, letting_go_of_the_throw_key_throws_one_stone) {
    Sim *sim = &fixture->sim;
    add_hero_on_flat_ground(sim);
    Input charging = { .aim = { 0, -1 }, .held[ACT_THROW] = true, .throw_charge_s = 0.5f };
    charging.pressed[ACT_THROW] = true;
    sim_step(sim, &charging);
    CHECK_INT(sim->stones.thrown, 0);
    Input let_go = { .aim = { 0, -1 }, .throw_charge_s = 1 };
    let_go.released[ACT_THROW] = true;
    sim_step(sim, &let_go);
    CHECK_INT(sim->stones.thrown, 1);
    const float full_charge_mps = 12;
    CHECK_NEAR(sim->bodies.vel_y[sim->stones.ids[0]], -full_charge_mps / sqrtf(2), 1e-2);
    CHECK_NEAR(sim->bodies.vel_x[sim->stones.ids[0]], 0, 0);
    /* it already flies on the step it is let go, so what is drawn next has moved */
    CHECK_NEAR(sim->bodies.pos_y[sim->stones.ids[0]],
               FLAT_Y_M - ARM_M - full_charge_mps / sqrtf(2) * SIM_DT_S, 1e-3);
}

/* a stone takes the thrower's velocity, and one who pushes against the edge has none */
TEST_F(SmallSims, throw_while_pushing_against_the_edge_is_no_harder) {
    Sim *sim = &fixture->sim;
    Entity *hero = &sim->world.ents[add_hero_on_flat_ground(sim)];
    const float tap_mps = 4 / sqrtf(2);
    Input west = { .move = { -1, 0 }, .aim = { -1, 0 }, .held[ACT_RUN] = true };
    hero->pos.x = 1;
    step_n(sim, &west, SIM_HZ);
    west.released[ACT_THROW] = true;
    sim_step(sim, &west);
    CHECK_NEAR(sim->bodies.vel_x[sim->stones.ids[0]], -tap_mps, 1e-2);
    Input east = { .move = { 1, 0 }, .aim = { 1, 0 } }; /* away from the edge it counts again */
    step_n(sim, &east, 2 * SIM_HZ);
    east.released[ACT_THROW] = true;
    sim_step(sim, &east);
    CHECK_NEAR(sim->bodies.vel_x[sim->stones.ids[1]], HERO_WALK_MPS + tap_mps, 1e-2);
}

/* she is solid for the stones: one thrown at her chest at 8 m/s does not come out behind her. It
 * comes back at (m - 0.1 M) / (M + m) of that. */
TEST_F(SmallSims, a_stone_that_hits_the_hero_does_not_pass_through_her) {
    Sim *sim = &fixture->sim;
    const Entity *hero = &sim->world.ents[add_hero_on_flat_ground(sim)];
    const Vec3 at_chest = { FLAT_X_M - 1, FLAT_Y_M, 1.3f };
    REQUIRE(stones_add(&sim->stones, &sim->bodies, at_chest, (Vec3){ 8, 0, 0 }));
    const BodyId stone = sim->stones.ids[0];
    const Input idle = input_neutral();
    step_n(sim, &idle, 20);
    CHECK_NEAR(sim->bodies.vel_x[stone], 8 * (1.4f - 5.5f) / 56.4f, 5e-3); /* less the drag */
    step_n(sim, &idle, 2 * SIM_HZ);
    CHECK(sim->bodies.pos_x[stone] < hero->pos.x - BODY_RADIUS_M - STONE_RADIUS_M + 1e-3f);
}

/* also a test of the step order: with the bodies before the world she would be a step behind */
TEST_F(SmallSims, the_body_the_stones_meet_is_where_the_hero_is) {
    Sim *sim = &fixture->sim;
    const Entity *hero = &sim->world.ents[add_hero_on_flat_ground(sim)];
    step_n(sim, &(Input){ .move = { 1, 0 } }, 30);
    Vec3 body = bodies_pos_at(&sim->bodies, sim->hero_body, 1);
    CHECK_NEAR(body.x, hero->pos.x, 1e-5);
    CHECK_NEAR(body.z, hero->pos.z + BODY_RADIUS_M, 1e-5);
    CHECK_NEAR(sim->bodies.vel_x[sim->hero_body], hero->vel.x, 1e-3);
    CHECK(hero->vel.x > 1);
    sim_place_hero(sim, (Vec2){ 5, 6 }); /* at once: nothing in between is hit */
    sim_step(sim, &(Input){ 0 });
    CHECK_NEAR(sim->bodies.pos_x[sim->hero_body], 5, 1e-5);
    CHECK_NEAR(sim->bodies.vel_x[sim->hero_body], 0, 0);
}

/* A stone turning at 20 rad/s hits her chest: her friction, 0.5, is ample to stop the slip of 1
 * m/s, so the ball leaves sideways at 2/7 of it, less what rolling resistance takes. Without
 * friction it would come straight back. */
TEST_F(SmallSims, a_turning_stone_glances_off_her_clothes) {
    Sim *sim = &fixture->sim;
    add_hero_on_flat_ground(sim);
    const Vec3 at_chest = { FLAT_X_M - 0.5f, FLAT_Y_M, 1.2f };
    REQUIRE(stones_add(&sim->stones, &sim->bodies, at_chest, (Vec3){ 9, 0, 0 }));
    const BodyId stone = sim->stones.ids[0];
    sim->bodies.spin_z[stone] = 20;
    step_n(sim, &(Input){ 0 }, 2);
    const float grips_mps = 20 * STONE_RADIUS_M * 2 / 7;
    CHECK(fabsf(sim->bodies.vel_y[stone]) > 0.7f * grips_mps);
    CHECK(fabsf(sim->bodies.vel_y[stone]) <= grips_mps);
}

/* a stone asleep on her head does not stay in the air when a place key takes her away */
TEST_F(SmallSims, what_lay_on_the_hero_falls_when_she_is_placed_elsewhere) {
    Sim *sim = &fixture->sim;
    add_hero_on_flat_ground(sim);
    sim_step(sim, &(Input){ 0 });
    const Vec3 on_head = { FLAT_X_M, FLAT_Y_M, BODY_HEIGHT_M + STONE_RADIUS_M };
    REQUIRE(stones_add(&sim->stones, &sim->bodies, on_head, (Vec3){ 0, 0, 0 }));
    const BodyId stone = sim->stones.ids[0];
    step_n(sim, &(Input){ 0 }, 2 * SIM_HZ);
    REQUIRE(sim->bodies.flags[stone] & BODY_ASLEEP);
    REQUIRE(sim->bodies.pos_z[stone] > BODY_HEIGHT_M);
    sim_place_hero(sim, (Vec2){ 5, 5 });
    step_n(sim, &(Input){ 0 }, 2 * SIM_HZ);
    CHECK_NEAR(sim->bodies.pos_z[stone], STONE_RADIUS_M, 1e-4);
}

TEST_F(SmallSims, a_post_stops_the_hero_and_her_throw) {
    Sim *sim = &fixture->sim;
    const Entity *hero = &sim->world.ents[add_hero_on_flat_ground(sim)];
    Shape post = shape_post((Vec3){ FLAT_X_M + 2, FLAT_Y_M, 0 }, 0.15f, 3);
    colliders_add(&sim->colliders, &post, &SURFACE_WOOD);
    step_n(sim, &(Input){ .move = { 1, 0 }, .held[ACT_RUN] = true }, 2 * SIM_HZ);
    CHECK_NEAR(hero->pos.x, FLAT_X_M + 2 - 0.15f - BODY_RADIUS_M, 1e-3);
    Input let_go = { .aim = { 1, 0 }, .throw_charge_s = 1 };
    let_go.released[ACT_THROW] = true;
    sim_step(sim, &let_go);
    step_n(sim, &(Input){ 0 }, 3 * SIM_HZ);
    CHECK(sim->bodies.pos_x[sim->stones.ids[0]] < FLAT_X_M + 2);
}

TEST_F(SmallSims, throw_key_without_a_hero_throws_nothing) {
    Input let_go = { .aim = { 1, 0 } };
    let_go.released[ACT_THROW] = true;
    sim_step(&fixture->sim, &let_go);
    CHECK_INT(fixture->sim.stones.thrown, 0);
}
