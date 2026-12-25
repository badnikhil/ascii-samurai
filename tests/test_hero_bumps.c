#include <math.h>

#include "check.h"

#include "clock.h"
#include "hero.h"
#include "hero_fixture.h"
#include "physics_constants.h"
#include "sim.h"

static const Vec2 SLANT = { 0.6f, -0.8f }; /* along no axis */

static float along(Vec3 v, Vec2 way);
static Vec3 ball_at(const Field *f, BodyId ball);
static Vec3 ball_vel(const Field *f, BodyId ball);
static BodyId add_ball(Field *f, Vec3 at, float mass_kg, Vec3 vel_mps);

FIXTURE(Field, field_setup, field_teardown)

/* Two posts leave 5 mm less than she is wide. At her own pace, which begins with 1.5 mm a step, she
 * walks into the gap from several sides, stops there, and the key back takes her out. */
TEST_F(Field, she_comes_out_of_a_gap_that_is_too_narrow) {
    for (int32_t i = -1; i <= 1; i += 2) {
        const float aside_m = (float)i * (HERO_RADIUS_M + 0.15f - 0.0025f);
        const Shape post = shape_post((Vec3){ MIDDLE_M + 1, MIDDLE_M + aside_m, 0 }, 0.15f, 3);
        REQUIRE(colliders_add(&fixture->sim.colliders, &post, &SURFACE_WOOD) != COLLIDER_NONE);
    }
    for (int32_t i = -10; i <= 10; i++) {
        sim_place_hero(&fixture->sim, (Vec2){ MIDDLE_M, MIDDLE_M });
        Input in = keys(1, 0.03f * (float)i), back = keys(-1, 0);
        field_step(fixture, &in, 3 * SIM_HZ);
        CHECK(she(fixture)->pos.x < MIDDLE_M + 1.1f);
        const float from_x = she(fixture)->pos.x;
        field_step(fixture, &back, SIM_HZ);
        CHECK(she(fixture)->pos.x < from_x - 0.7f);
    }
}

TEST_F(Field, a_step_against_a_wall_is_over_at_once) {
    Shape wall =
        shape_wall((Vec3){ MIDDLE_M + HERO_RADIUS_M + 0.1f, MIDDLE_M, 0 }, (Vec2){ 0.1f, 2 }, 3);
    REQUIRE(colliders_add(&fixture->sim.colliders, &wall, &SURFACE_WOOD) != COLLIDER_NONE);
    Input east = keys(1, 0), none = keys(0, 0);
    field_step(fixture, &east, 3);
    field_step(fixture, &none, 2);
    CHECK_NEAR(vec2_len(fixture->sim.hero.step_to), 0, 0);
}

TEST_F(Field, on_a_block_she_stands_level_whatever_the_ground_under_it) {
    Sim *sim = &fixture->sim;
    const float rise = slope_of(40);
    tilt(&sim->terrain, rise);
    Shape block = shape_wall((Vec3){ MIDDLE_M, MIDDLE_M, 0 }, (Vec2){ 1, 1 }, rise * MIDDLE_M + 2);
    REQUIRE(colliders_add(&sim->colliders, &block, &SURFACE_WOOD) != COLLIDER_NONE);
    entity_place(she(fixture), (Vec3){ MIDDLE_M, MIDDLE_M, rise * MIDDLE_M + 2 });
    Input none = keys(0, 0);
    field_step(fixture, &none, 2 * SIM_HZ);
    CHECK_NEAR(she(fixture)->pos.y, MIDDLE_M, 0);
    CHECK_NEAR(she(fixture)->pos.z, rise * MIDDLE_M + 2, 1e-4);
}

/* A stone of 1.4 kg at 9 m/s, e = 0.1, from the four sides and between them: m v (1 + e) / (M + m)
 * = 0.246 m/s, gone after v - 3 ln(1 + v / 3) = 0.95 cm. Each hits at another moment of a step. */
TEST_F(Field, a_stone_nudges_her_and_she_catches_herself) {
    Input none = keys(0, 0);
    for (int32_t i = 0; i < 6; i++) {
        const float angle = 0.4f + (float)i * TAU_F / 6;
        const Vec2 way = { cosf(angle), sinf(angle) };
        sim_place_hero(&fixture->sim, (Vec2){ MIDDLE_M, MIDDLE_M });
        const float from_m = 0.6f + 9 * STEP_S * (float)i / 6;
        const Vec3 chest = { MIDDLE_M - from_m * way.x, MIDDLE_M - from_m * way.y, 1.2f };
        const Vec3 flies = { 9 * way.x, 9 * way.y, 0 };
        REQUIRE(stones_add(&fixture->sim.stones, &fixture->sim.bodies, chest, flies));
        float fastest_mps = 0;
        for (int32_t k = 0; k < SIM_HZ / 2; k++) {
            field_step(fixture, &none, 1);
            fastest_mps = fmaxf(fastest_mps, along(she(fixture)->vel, way));
        }
        const Vec3 went = vec3_sub(she(fixture)->pos, (Vec3){ MIDDLE_M, MIDDLE_M, 0 });
        CHECK_NEAR(fastest_mps, 1.4f * 9 * 1.1f / (HERO_MASS_KG + 1.4f), 0.005);
        CHECK_NEAR(vec3_len(she(fixture)->vel), 0, 0);
        CHECK_NEAR(along(went, way), 0.0095, 0.003); /* it moves her in that step too */
        CHECK_NEAR(vec3_len(went), along(went, way), 5e-4);
        CHECK_NEAR(fixture->sim.hero.heading_rad, 0, 0); /* it does not turn her */
    }
}

/* She runs into a ball of her own weight that lies there: after the blow she has (1 - e) / 2 of her
 * speed and the ball (1 + e) / 2, and what is hers goes on from there. */
TEST_F(Field, she_loses_the_momentum_she_gives) {
    Sim *sim = &fixture->sim;
    const Vec3 at = { MIDDLE_M + SLANT.x, MIDDLE_M + SLANT.y, 0.3f };
    const BodyId ball = add_ball(fixture, at, HERO_MASS_KG, (Vec3){ 0, 0, 0 });
    Input run = run_keys(SLANT.x, SLANT.y);
    she(fixture)->vel = (Vec3){ 4 * SLANT.x, 4 * SLANT.y, 0 };
    float before_mps = 0;
    for (int32_t i = 0; i < SIM_HZ && sim->bodies.vel_x[ball] == 0; i++) {
        before_mps = along(she(fixture)->vel, SLANT);
        field_step(fixture, &run, 1);
    }
    const float push_mps = (HERO_RUN_MPS - before_mps) * (1 - expf(-STEP_S / RUN_TAU_S));
    const float at_blow_mps = before_mps + push_mps;
    CHECK_NEAR(along(she(fixture)->vel, SLANT), 0.45f * at_blow_mps, 0.01);
    const float rubbed_mps = GRASS_FRICTION * GRAVITY_MPS2 * STEP_S; /* by the ground, at most */
    const float both_mps = along(ball_vel(fixture, ball), SLANT) + along(she(fixture)->vel, SLANT);
    CHECK(both_mps < at_blow_mps + 1e-3f && both_mps > at_blow_mps - rubbed_mps);
}

/* She pushes with F = mu M g while she is far from her speed. A ball of m = 100 kg that rolls on
 * the grass (c = 0.08) and rubs against her clothes (f = 0.5) feels N = F - M a of it, and
 * N (1 - f) - c (m g + f N) = 7/5 m a: together 0.50 m/s^2. */
TEST_F(Field, she_and_a_heavy_ball_push_each_other) {
    const float M = HERO_MASS_KG, m = 100, f = 0.5f, c = 0.08f;
    const float F = GRASS_FRICTION * M * GRAVITY_MPS2, share = 1 - f - c * f;
    const float theory_mps2 = (share * F - c * m * GRAVITY_MPS2) / (1.4f * m + share * M);
    const Vec3 at = { MIDDLE_M + 0.6f * SLANT.x, MIDDLE_M + 0.6f * SLANT.y, 0.35f };
    const BodyId ball = add_ball(fixture, at, m, (Vec3){ 0, 0, 0 });
    Input run = run_keys(SLANT.x, SLANT.y);
    field_step(fixture, &run, SIM_HZ / 2);
    const float from_mps = along(she(fixture)->vel, SLANT);
    field_step(fixture, &run, SIM_HZ / 4);
    const float to_mps = along(she(fixture)->vel, SLANT);
    CHECK_REL((to_mps - from_mps) * 4, theory_mps2, 0.05);
    CHECK_NEAR(to_mps, along(ball_vel(fixture, ball), SLANT), 0.02);
}

/* also one of 10 cm radius: she steps over balls of up to 7 cm */
TEST_F(Field, a_boulder_stops_her) {
    const float RADII_M[] = { 0.35f, 0.1f };
    Input run = run_keys(SLANT.x, SLANT.y);
    for (int32_t i = 0; i < 2; i++) {
        sim_place_hero(&fixture->sim, (Vec2){ MIDDLE_M, MIDDLE_M });
        const Vec3 at = { MIDDLE_M + 2 * SLANT.x, MIDDLE_M + 2 * SLANT.y, RADII_M[i] };
        const BodyId ball = add_ball(fixture, at, 1e6f, (Vec3){ 0, 0, 0 });
        float hardest_mps2 = 0;
        for (int32_t k = 0; k < 3 * SIM_HZ; k++) {
            field_step(fixture, &run, 1);
            hardest_mps2 = fmaxf(hardest_mps2, vec2_len(sim_hero_motion(&fixture->sim).accel_mps2));
        }
        CHECK_NEAR(hardest_mps2, GRAVITY_MPS2, 1e-3); /* the blow is 100 times that */
        CHECK_NEAR(vec3_len(she(fixture)->vel), 0, 0.02);
        const Vec3 apart = vec3_sub(ball_at(fixture, ball), she(fixture)->pos);
        const float touch_m = i == 0 ? HERO_RADIUS_M + 0.35f : 0.29f; /* under her round end */
        CHECK_NEAR(hypotf(apart.x, apart.y), touch_m, 0.01);
        bodies_remove(&fixture->sim.bodies, ball);
    }
}

/* stones in her way at every half metre: she kicks them away and does not stumble, whether she or
 * the stones came first into the pool (those that have not fallen asleep yet) */
TEST_F(Field, small_stones_do_not_stop_her) {
    Sim *sim = &fixture->sim;
    Input run = run_keys(1, 0);
    for (int32_t round = 0; round < 2; round++) {
        sim_place_hero(sim, (Vec2){ 20, 30 + 20 * (float)round });
        for (int32_t i = 0; i < STONES_MAX; i++) {
            const Vec3 at = { 21 + 0.5f * (float)i,
                              she(fixture)->pos.y + 0.02f * (float)(i % 7 - 3), STONE_RADIUS_M };
            REQUIRE(stones_add(&sim->stones, &sim->bodies, at, (Vec3){ 0, 0, 0 }));
        }
        if (round == 1) {
            sim_set_hero(sim, sim->hero_entity);
        }
        const float line_y = she(fixture)->pos.y;
        she(fixture)->vel.x = HERO_RUN_MPS;
        float slowest_mps = HERO_RUN_MPS, thrown_m = 0;
        for (int32_t i = 0; i < 5 * SIM_HZ; i++) {
            field_step(fixture, &run, 1);
            slowest_mps = fminf(slowest_mps, she(fixture)->vel.x);
            thrown_m = fmaxf(thrown_m, fabsf(she(fixture)->pos.y - line_y));
        }
        CHECK(slowest_mps > 0.98f * HERO_RUN_MPS);
        CHECK(thrown_m < 1e-3f);
        CHECK(ball_at(fixture, sim->stones.ids[0]).x > 22);
    }
}

/* rolled over by half a ton, with a wall behind her */
TEST_F(Field, nothing_pushes_her_into_a_wall) {
    Shape wall = shape_wall((Vec3){ MIDDLE_M + 0.6f, MIDDLE_M, 0 }, (Vec2){ 0.1f, 5 }, 3);
    REQUIRE(colliders_add(&fixture->sim.colliders, &wall, &SURFACE_WOOD) != COLLIDER_NONE);
    add_ball(fixture, (Vec3){ MIDDLE_M - 3, MIDDLE_M + 0.05f, 0.4f }, 500, (Vec3){ 8, 0, 0 });
    Input none = keys(0, 0);
    for (int32_t i = 0; i < 3 * SIM_HZ; i++) {
        field_step(fixture, &none, 1);
        const Vec3 at = she(fixture)->pos;
        CHECK(shape_footprint_gap(&wall, (Vec2){ at.x, at.y }).gap_m > HERO_RADIUS_M - 2e-3f);
        CHECK_NEAR(at.z, 0, 0);
    }
}

TEST_F(Field, hero_put_elsewhere_stands_still_and_keeps_facing) {
    Input north = run_keys(0, 1);
    field_step(fixture, &north, 3 * SIM_HZ);
    sim_place_hero(&fixture->sim, (Vec2){ 20, 20 });
    const HeroMotion m = sim_hero_motion(&fixture->sim);
    CHECK_NEAR(vec3_len(m.vel) + vec2_len(m.accel_mps2) + fabsf(m.turn_radps), 0, 0);
    CHECK_NEAR(m.heading_rad, PI_F / 2, 0.01);
    field_step(fixture, &north, SIM_HZ);
    CHECK(she(fixture)->vel.y < HERO_RUN_MPS);
}

static float along(Vec3 v, Vec2 way) {
    return v.x * way.x + v.y * way.y;
}

static Vec3 ball_at(const Field *f, BodyId ball) {
    return bodies_pos_at(&f->sim.bodies, ball, 1);
}

static Vec3 ball_vel(const Field *f, BodyId ball) {
    const Bodies *b = &f->sim.bodies;
    return (Vec3){ b->vel_x[ball], b->vel_y[ball], b->vel_z[ball] };
}

static BodyId add_ball(Field *f, Vec3 at, float mass_kg, Vec3 vel_mps) {
    BodySpawn ball = body_spawn_sphere(at, at.z, mass_kg);
    ball.vel_mps = vel_mps;
    return bodies_add(&f->sim.bodies, &ball);
}
