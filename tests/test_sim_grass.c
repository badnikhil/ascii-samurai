#include <math.h>
#include <stddef.h>
#include <stdio.h>

#include "check.h"

#include "grass_fixture.h"
#include "grass_trail.h"
#include "sim.h"
#include "sim_fixture.h"

#define COLS_OF_WAY 12 /* of the cells that she walks over */
#define ROWS_OF_WAY 5

static void walker_in_calm_grass(Sim *sim, Vec2 at, uint8_t length_cm);
static double most_lying(const Grass *grass);

FIXTURE(SmallSims, small_sims_setup, small_sims_teardown)

/* rolling alone slows it by 5/7 c g: 3.57 m from 2 m/s with the 0.08 of short grass, 2.00 m with
 * the 0.143 of grass of 90 cm */
TEST_F(SmallSims, stone_rolls_half_as_far_in_tall_grass) {
    Sim *sims[] = { &fixture->sim, &fixture->other_seed };
    double rolled_m[2];
    plant_evenly(&sims[1]->grass, 90, 90);
    for (int32_t i = 0; i < 2; i++) {
        const float r = STONE_RADIUS_M;
        const BodySpawn stone = { .pos = { FLAT_X_M, FLAT_Y_M, r },
                                  .vel_mps = { 2, 0, 0 },
                                  .spin_rad_s = { 0, 2 / r, 0 },
                                  .radius_m = r,
                                  .mass_kg = 1.4f,
                                  .friction = 1 };
        const BodyId id = bodies_add(&sims[i]->bodies, &stone);
        step_n(sims[i], &(Input){ 0 }, 5 * SIM_HZ);
        rolled_m[i] = (double)(bodies_pos_at(&sims[i]->bodies, id, 1).x - FLAT_X_M);
    }
    CHECK_NEAR(rolled_m[0], 3.57, 0.05);
    CHECK_NEAR(rolled_m[1], 2.00, 0.03);
}

/* She walks east. Her prints lie 0.7 m apart, and what her legs fold on their way joins them. The
 * grass meets two legs and her hips, not the capsule that stones bounce off. */
TEST_F(SmallSims, her_track_through_the_grass_has_no_gaps) {
    Sim *sim = &fixture->sim;
    const Grass *grass = &sim->grass;
    plant_evenly(&sim->grass, 60, 60);
    sim->grass.is_sown = true;
    add_hero_on_flat_ground(sim);
    step_n(sim, &(Input){ .move = { 1, 0 } }, 4 * SIM_HZ);
    double weakest = 1, strongest = 0;
    const GroundCell from = ground_cell_of((Vec2){ FLAT_X_M + 1, FLAT_Y_M });
    for (int32_t col = 0; col < 12; col++) {
        uint8_t level = 0;
        for (int32_t row = -2; row <= 2; row++) {
            const uint8_t here =
                grass->lying[ground_index(grass->grid, from.ix + col, from.iy + row)];
            level = here > level ? here : level;
        }
        weakest = fmin(weakest, (double)grass_lying_share(level));
        strongest = fmax(strongest, (double)grass_lying_share(level));
    }
    CHECK(weakest > 0.3);
    const double under_a_sole = 1 - exp(-26.7 / 30); /* 1.09 body weights on it */
    CHECK(strongest > 0.8 * under_a_sole && strongest < 1.01 * under_a_sole);
    CHECK_INT(grass->obstacle_count, 3);
    for (int32_t i = 0; i < grass->obstacle_count; i++) {
        CHECK(grass->obstacles[i].radius_m < BODY_RADIUS_M);
    }
}

/* In 35 cm of grass and no wind, on lines a few cm apart over the cells of 25 cm: some tuft in
 * every cell of her way leans well over, and comes back past upright when she is gone. */
TEST_F(SmallSims, her_legs_sway_the_grass_on_every_line_that_she_walks) {
    const Grass *grass = &fixture->sim.grass;
    for (int32_t line = 0; line < 5; line++) {
        walker_in_calm_grass(&fixture->sim, (Vec2){ FLAT_X_M, FLAT_Y_M + 0.05f * (float)line }, 35);
        const GroundCell from = ground_cell_of((Vec2){ FLAT_X_M + 1, FLAT_Y_M - 0.5f });
        Vec2 furthest[COLS_OF_WAY][ROWS_OF_WAY] = { 0 };
        float back[COLS_OF_WAY] = { 0 };
        for (int32_t i = 0; i < 6 * SIM_HZ; i++) {
            sim_step(&fixture->sim, &(Input){ .move = { 1, 0 } });
            for (int32_t n = 0; n < COLS_OF_WAY * ROWS_OF_WAY; n++) {
                const int32_t col = n / ROWS_OF_WAY, row = n % ROWS_OF_WAY;
                Vec2 *most = &furthest[col][row];
                const GroundCell cell = { from.ix + col, from.iy + row };
                const Vec2 lean = grass_sway_at(grass, cell).lean_rad;
                *most = vec2_len(lean) > vec2_len(*most) ? lean : *most;
                back[col] = fminf(back[col], vec2_dot(lean, vec2_norm(*most)));
            }
        }
        double least = 10, least_back = 10;
        for (int32_t col = 0; col < COLS_OF_WAY; col++) {
            double most = 0;
            for (int32_t row = 0; row < ROWS_OF_WAY; row++) {
                most = fmax(most, (double)vec2_len(furthest[col][row]));
            }
            least = fmin(least, most);
            least_back = fmin(least_back, (double)-back[col]);
        }
        printf("    %2d cm aside: every cell leans over %.2f rad and back %.3f\n", line * 5, least,
               least_back);
        CHECK(least > 0.26); /* 15 degrees */
        CHECK(least_back > 0.02);
    }
}

/* the posts that the grass meets go where her body goes, each at its own speed */
TEST_F(SmallSims, grass_meets_her_legs_as_they_swing) {
    Sim *sim = &fixture->sim;
    walker_in_calm_grass(sim, (Vec2){ FLAT_X_M, FLAT_Y_M }, 60);
    step_n(sim, &(Input){ .move = { 1, 0 } }, SIM_HZ);
    float fastest = 0, slowest = 10;
    for (int32_t i = 0; i < SIM_HZ; i++) {
        sim_step(sim, &(Input){ .move = { 1, 0 } });
        const GrassObstacle *parts = sim->grass.obstacles;
        for (int32_t side = 0; side < SIDE_COUNT; side++) {
            const Vec3 ankle = sim->gait.body.joint[joint_of(JOINT_ANKLE, side)];
            CHECK(fabsf(parts[side].at_m.x - ankle.x) < 0.25f);
            CHECK(parts[side].centre_up_m - parts[side].radius_m < ankle.z); /* down to the sole */
            CHECK(parts[side].radius_m > 0.04f && parts[side].radius_m < 0.08f); /* a calf */
            fastest = fmaxf(fastest, parts[side].vel_mps.x);
            slowest = fminf(slowest, parts[side].vel_mps.x);
        }
        CHECK_NEAR(parts[SIDE_COUNT].vel_mps.x, HERO_WALK_MPS, 0.4);
    }
    CHECK(fastest > 2 * HERO_WALK_MPS); /* the leg that swings goes past the one that stands */
    CHECK(slowest < 0.7f * HERO_WALK_MPS);
}

TEST_F(SmallSims, feet_in_the_air_or_on_a_block_leave_the_grass_alone) {
    Sim *sim = &fixture->sim, *on_block = &fixture->other_seed;
    walker_in_calm_grass(sim, (Vec2){ FLAT_X_M, FLAT_Y_M }, 60);
    sim->world.ents[sim->hero_entity].pos.z = 2;
    step_n(sim, &(Input){ 0 }, 30); /* she has fallen 1.2 of the 2 m */
    CHECK_NEAR(most_lying(&sim->grass), 0, 0);
    step_n(sim, &(Input){ 0 }, SIM_HZ);
    CHECK(most_lying(&sim->grass) > 0.3);

    const Shape block = shape_wall((Vec3){ FLAT_X_M, FLAT_Y_M, 0 }, (Vec2){ 1, 1 }, 0.2f);
    colliders_add(&on_block->colliders, &block, &SURFACE_WOOD);
    walker_in_calm_grass(on_block, (Vec2){ FLAT_X_M, FLAT_Y_M }, 60);
    on_block->world.ents[on_block->hero_entity].pos.z = 0.2f;
    step_n(on_block, &(Input){ 0 }, SIM_HZ);
    CHECK_NEAR(on_block->world.ents[on_block->hero_entity].pos.z, 0.2, 0.01);
    CHECK_NEAR(most_lying(&on_block->grass), 0, 0);
}

TEST_F(SmallSims, faster_runner_presses_harder) {
    Sim *sims[] = { &fixture->sim, &fixture->other_seed };
    const float speeds_mps[] = { 2.5f, 7 };
    /* she runs with her feet 0.06 m to each side: so a sole goes over the middles of the tufts */
    const float over_middles_m = FLAT_Y_M + GROUND_CELL_M / 2 + 0.06f;
    double lying[2];
    for (int32_t i = 0; i < 2; i++) {
        walker_in_calm_grass(sims[i], (Vec2){ FLAT_X_M, over_middles_m }, 60);
        sim_set_hero_pace(sims[i], (HeroPace){ HERO_WALK_MPS, speeds_mps[i], 0, 0 });
        step_n(sims[i], &(Input){ .move = { 1, 0 }, .held[ACT_RUN] = true }, 3 * SIM_HZ);
        /* the hardest trodden tuft: it takes some steps until a sole meets one in the middle */
        lying[i] = most_lying(&sims[i]->grass);
    }
    /* at 2.2 and 6.1 m/s, as the grass slows her: 2.14 and 2.93 body weights on a sole */
    CHECK_NEAR(lying[0], 1 - exp(-2.14 * 24.5 / 30), 0.04);
    CHECK_NEAR(lying[1], 1 - exp(-2.93 * 24.5 / 30), 0.04);
}

/* the way before her counts, not the shoots that lie under her already */
TEST_F(SmallSims, tall_grass_slows_her_and_a_trail_less) {
    Sim *sim = &fixture->sim;
    const Input east = { .move = { 1, 0 } };
    const Entity *hero = &sim->world.ents[0];
    walker_in_calm_grass(sim, (Vec2){ FLAT_X_M, FLAT_Y_M }, 60);
    REQUIRE(sim->hero_entity == 0);
    step_n(sim, &east, 3 * SIM_HZ);
    CHECK_NEAR(hero->vel.x, HERO_WALK_MPS / sqrtf(1.3f), 0.01);

    const size_t cells = (size_t)sim->ground.cols * (size_t)sim->ground.rows;
    memset(sim->grass.lying, grass_lying_level(0.5f), cells);
    step_n(sim, &east, 2 * SIM_HZ);
    CHECK_NEAR(hero->vel.x, HERO_WALK_MPS / sqrtf(1.15f), 0.01);

    memset(sim->grass.cover, 0, cells);
    step_n(sim, &east, 2 * SIM_HZ);
    CHECK_NEAR(hero->vel.x, HERO_WALK_MPS, 0.01);
}

/* over a block she goes as on a road, whatever grows round it */
TEST_F(SmallSims, grass_under_a_block_does_not_slow_her) {
    Sim *sim = &fixture->sim;
    const Shape block = shape_wall((Vec3){ FLAT_X_M + 3, FLAT_Y_M, 0 }, (Vec2){ 5, 1 }, 0.2f);
    colliders_add(&sim->colliders, &block, &SURFACE_WOOD);
    walker_in_calm_grass(sim, (Vec2){ FLAT_X_M, FLAT_Y_M }, 60);
    sim->world.ents[sim->hero_entity].pos.z = 0.2f;
    step_n(sim, &(Input){ .move = { 1, 0 } }, 3 * SIM_HZ);
    CHECK_NEAR(sim->world.ents[sim->hero_entity].pos.z, 0.2, 0.01);
    CHECK_NEAR(sim->world.ents[sim->hero_entity].vel.x, HERO_WALK_MPS, 0.01);
}

/* a runner's foot presses harder than a walker's; after 6 hours 1 / e of the trail is left */
TEST_F(SmallSims, her_steps_leave_a_trail_that_rises_again) {
    Sim *sims[] = { &fixture->sim, &fixture->other_seed };
    double lying[2];
    for (int32_t i = 0; i < 2; i++) {
        Input east = { .move = { 1, 0 } };
        east.held[ACT_RUN] = i == 1;
        plant_evenly(&sims[i]->grass, 60, 60);
        sims[i]->grass.is_sown = true;
        add_hero_on_flat_ground(sims[i]);
        step_n(sims[i], &east, SIM_HZ);
        lying[i] = most_lying(&sims[i]->grass);
    }
    CHECK(lying[0] > 0.3 && lying[1] > 1.3 * lying[0]);
    sim_set_hero(&fixture->sim, SIM_NO_HERO);
    clock_set_time_scale(&fixture->sim.clock, 3600);
    step_n(&fixture->sim, &(Input){ 0 }, 6 * 60);
    CHECK_NEAR(most_lying(&fixture->sim.grass) / lying[0], exp(-1), 0.01);
}

/* grass that nothing has touched yet, and the hero in it */
static void walker_in_calm_grass(Sim *sim, Vec2 at, uint8_t length_cm) {
    plant_evenly(&sim->grass, length_cm, length_cm);
    sim->grass.is_sown = true;
    grass_pluck(&sim->grass, (Vec2){ 0, 0 });
    wind_set_mean(&sim->wind, (Vec2){ 0, 0 });
    if (sim->hero_entity == SIM_NO_HERO) {
        add_hero_on_flat_ground(sim);
    }
    sim->world.ents[sim->hero_entity].pos = (Vec3){ at.x, at.y, 0 };
}

/* the largest share of a tuft that lies */
static double most_lying(const Grass *grass) {
    uint8_t level = 0;
    for (int32_t i = 0; i < grass->grid->cols * grass->grid->rows; i++) {
        level = grass->lying[i] > level ? grass->lying[i] : level;
    }
    return (double)grass_lying_share(level);
}
