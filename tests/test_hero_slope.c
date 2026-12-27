#include <math.h>

#include "check.h"

#include "clock.h"
#include "hero.h"
#include "hero_fixture.h"
#include "physics_constants.h"
#include "sim.h"

static float settled_speed(float rise, bool uphill, bool runs);

FIXTURE(Walker, walker_setup, walker_teardown)
FIXTURE(Field, field_setup, field_teardown)

/* exp(-3.5 (s + 0.05)) / exp(-0.175) */
TEST(slope_factor_is_toblers) {
    CHECK_NEAR(hero_slope_factor(0), 1, 1e-6);
    CHECK_NEAR(hero_slope_factor(slope_of(10)), 0.54, 0.01);
    CHECK_NEAR(hero_slope_factor(slope_of(20)), 0.28, 0.01);
    CHECK_NEAR(hero_slope_factor(-slope_of(20)), 0.397, 0.001);
    CHECK_NEAR(hero_slope_factor(-0.05f), exp(0.175), 1e-5); /* 6 km/h against 5.04 */
    CHECK(hero_slope_factor(-0.04f) < hero_slope_factor(-0.05f));
    CHECK(hero_slope_factor(-0.06f) < hero_slope_factor(-0.05f));
}

/* 1.2 times the work of a road in grass of 0.4 m, 1.5 times in 1 m, and power ~ speed^2 */
/* On a flight of 0.21 on 0.36 people walk 0.5 m a second (Fruin 1971); a step costs the time of its
 * height at 0.46 m a second, at any pace that much less. */
TEST(steps_factor_is_that_of_stairs) {
    CHECK_NEAR(hero_steps_factor(0), 1, 0);
    CHECK_NEAR(HERO_WALK_MPS * hero_steps_factor(0.21f / 0.36f), 0.5, 0.01);
    CHECK_NEAR(HERO_WALK_MPS * hero_steps_factor(-0.21f / 0.36f), 0.5, 0.01);
}

/* over one step onto a wide floor, against the same way on the level */
TEST_F(Field, a_step_costs_the_time_of_its_height) {
    static const float HIGH_M[] = { 0.095f, 0.21f, 0.42f };
    Sim *sim = &fixture->sim;
    const Input east = keys(1, 0);
    float level_s = 0;
    for (int32_t i = -1; i < 3; i++) {
        const float x = MIDDLE_M, y = MIDDLE_M;
        ColliderId id = COLLIDER_NONE;
        if (i >= 0) {
            const Shape block = shape_wall((Vec3){ x + 3, y, 0 }, (Vec2){ 3, 1 }, HIGH_M[i]);
            id = colliders_add(&sim->colliders, &block, &SURFACE_WOOD);
            REQUIRE(id != COLLIDER_NONE);
        }
        sim_place_hero(sim, (Vec2){ x - 2, y });
        int32_t steps = 0;
        while (she(fixture)->pos.x < x + 2 && steps < 20 * SIM_HZ) {
            field_step(fixture, &east, 1);
            steps++;
        }
        const float took_s = (float)steps * SIM_DT_S;
        if (i < 0) {
            level_s = took_s;
            continue;
        }
        /* she does not brake at once, so she is over a single one a little sooner */
        const float share = (took_s - level_s) * 0.46f / HIGH_M[i];
        CHECK(share > 0.65f && share < 1.05f);
        CHECK_NEAR(she(fixture)->pos.z, HIGH_M[i], 1e-4);
        colliders_remove(&sim->colliders, id);
    }
}

/* ... and on a flight long enough she goes at the pace of stairs, up and down */
TEST_F(Field, up_a_long_flight_she_goes_at_the_pace_of_stairs) {
    enum { STEPS = 12 };
    Sim *sim = &fixture->sim;
    const float x = MIDDLE_M, y = MIDDLE_M;
    for (int32_t i = 0; i < STEPS; i++) {
        const float half_m = (2 * STEPS - 1) * 0.18f - 0.36f * (float)i + 0.18f;
        const Shape step =
            shape_wall((Vec3){ x, y, 0 }, (Vec2){ half_m, 1 }, 0.21f * (float)(i + 1));
        REQUIRE(colliders_add(&sim->colliders, &step, &SURFACE_WOOD) != COLLIDER_NONE);
    }
    const float half_m = (2 * STEPS - 1) * 0.18f + 0.18f;
    sim_place_hero(sim, (Vec2){ x - half_m - 0.5f, y });
    const Input east = keys(1, 0);
    float from_s[2] = { 0, 0 }, to_s[2] = { 0, 0 };
    for (int32_t i = 0; i < 40 * SIM_HZ; i++) {
        field_step(fixture, &east, 1);
        const float at = she(fixture)->pos.x - x, now_s = (float)i * SIM_DT_S;
        for (int32_t way = 0; way < 2; way++) {
            const float from = way ? 1.0f : 1.0f - half_m;
            from_s[way] = at < from ? now_s : from_s[way];
            to_s[way] = at < from + half_m - 2 ? now_s : to_s[way];
        }
    }
    CHECK_NEAR((half_m - 2) / (to_s[0] - from_s[0]), 0.5, 0.02);
    CHECK_NEAR((half_m - 2) / (to_s[1] - from_s[1]), 0.5, 0.02);
}

TEST(grass_factor_keeps_her_power) {
    CHECK_NEAR(hero_grass_factor(0), 1, 0);
    CHECK_NEAR(hero_grass_factor(0.4f), 1 / sqrt(1.2), 1e-5);
    CHECK_NEAR(hero_grass_factor(1), 1 / sqrt(1.5), 1e-5);
}

TEST(she_is_slower_uphill_and_careful_downhill) {
    CHECK_NEAR(settled_speed(slope_of(10), true, false), 0.539 * 1.35, 2e-3);
    CHECK_NEAR(settled_speed(slope_of(20), true, true), 0.280 * 4.5, 3e-3);
    CHECK_NEAR(settled_speed(slope_of(20), false, true), 0.397 * 4.5, 3e-3);
    CHECK_NEAR(settled_speed(0.05f, false, false), 1.191 * 1.35, 2e-3);
}

/* gravity takes g sin of her grip: a = g cos^2 (mu - tan), 2.48 m/s^2 instead of up to 6.38 */
TEST_F(Walker, she_needs_longer_to_stop_downhill) {
    const float rise = slope_of(20), cos_sq = 1 / (1 + rise * rise);
    tilt(&fixture->terrain, rise);
    entity_place(&fixture->body, (Vec3){ MIDDLE_M, MIDDLE_M, rise * MIDDLE_M });
    fixture->body.vel.y = -HERO_RUN_MPS;
    Input none = keys(0, 0);
    CHECK_NEAR(seconds_until_speed(fixture, &none, 0),
               HERO_RUN_MPS / (GRAVITY_MPS2 * cos_sq * (GRASS_FRICTION - rise)), STEP_S);
}

/* mu 0.65 holds up to 33 degrees */
TEST_F(Walker, she_stands_where_friction_holds_and_slides_where_it_does_not) {
    Input none = keys(0, 0);
    for (int32_t degrees = 30; degrees <= 42; degrees += 4) {
        const float rise = slope_of((float)degrees), cos_sq = 1 / (1 + rise * rise);
        const float theory_mps2 = fmaxf(GRAVITY_MPS2 * cos_sq * (rise - GRASS_FRICTION), 0);
        tilt(&fixture->terrain, rise);
        entity_place(&fixture->body, (Vec3){ MIDDLE_M, MIDDLE_M, rise * MIDDLE_M });
        step(fixture, &none, SIM_HZ);
        CHECK_NEAR(fixture->body.vel.y, -theory_mps2, 2e-3);
        CHECK_NEAR(fixture->body.vel.x, 0, 0);
        CHECK((fixture->body.pos.y == MIDDLE_M) == (theory_mps2 == 0));
    }
}

TEST_F(Walker, she_cannot_run_up_what_does_not_hold_her) {
    const float rise = slope_of(40);
    tilt(&fixture->terrain, rise);
    entity_place(&fixture->body, (Vec3){ MIDDLE_M, MIDDLE_M, rise * MIDDLE_M });
    fixture->body.vel.y = HERO_RUN_MPS;
    Input north = run_keys(0, 1);
    float highest_m = 0;
    for (int32_t i = 0; i < 3 * SIM_HZ; i++) {
        step(fixture, &north, 1);
        highest_m = fmaxf(highest_m, fixture->body.pos.y - MIDDLE_M);
    }
    CHECK(highest_m < 3);
    CHECK(fixture->body.vel.y < -1);
}

TEST_F(Walker, nothing_pushes_her_in_the_air) {
    fixture->body.vel = (Vec3){ 3, 0, 4 };
    fixture->body.grounded = false;
    Input back = run_keys(-1, 0);
    step(fixture, &back, 20);
    CHECK(!fixture->body.grounded);
    CHECK_NEAR(fixture->body.vel.x, 3, 0);
    CHECK_NEAR(fixture->hero.heading_rad, 0, 0);
}

static float settled_speed(float rise, bool uphill, bool runs) {
    Walker w = { 0 };
    if (!CHECK(walker_setup(&w))) {
        return 0;
    }
    tilt(&w.terrain, rise);
    entity_place(&w.body, (Vec3){ MIDDLE_M, MIDDLE_M, rise * MIDDLE_M });
    Input in = keys(0, uphill ? 1 : -1);
    in.held[ACT_RUN] = runs;
    step(&w, &in, LONG_STEPS);
    const float mps = speed(&w);
    walker_teardown(&w);
    return mps;
}
