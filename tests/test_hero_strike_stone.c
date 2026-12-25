#include "check.h"

#include "clock.h"
#include "hero_strike_fixture.h"
#include "sim.h"

FIXTURE(Fencer, fencer_setup, fencer_teardown)

/* stone gives half of the speed back: the blade swings back round her hands, which hardly move, and
 * has no more energy than the blow left it */
TEST_F(Fencer, stone_throws_the_blade_back) {
    add_post(&fixture->sim, 0.2f, &SURFACE_STONE);
    cut(fixture);
    for (int32_t i = 0; i < SIM_HZ; i++) {
        step(fixture);
    }
    cut(fixture); /* from above */
    REQUIRE(come_to_strike(fixture, STRIKE_THROWN));
    const BladeStrike strike = sword_of(fixture)->last_strike;
    const SwordSweep at = sword_of(fixture)->sweep;
    step(fixture);
    const SwordSweep *now = &sword_of(fixture)->sweep;
    const Vec3 hilt_mps = vec3_scale(vec3_sub(now->base, at.base), SIM_HZ);
    const Vec3 tip_mps = vec3_scale(vec3_sub(now->tip, at.tip), SIM_HZ);
    const Vec3 swings = vec3_sub(tip_mps, hilt_mps);
    const Vec3 should = vec3_sub(strike.vel_tip, strike.vel_base);
    CHECK(vec3_dot(vec3_norm(swings), vec3_norm(should)) > 0.8f);
    CHECK(vec3_len(swings) > 0.5f * vec3_len(should));
    CHECK(vec3_len(hilt_mps) < 3); /* it came with 7 */
    CHECK(now->energy_j < at.energy_j - strike.energy_j);
    CHECK_INT(sword_of(fixture)->move, MOVE_GUARD);
    CHECK_INT(now->cutting, false);
}

/* in no step of a blow does the steel lie deeper in stone than its own back is high */
TEST_F(Fencer, blade_does_not_pass_through_stone_in_a_blow) {
    add_post(&fixture->sim, 0.2f, &SURFACE_STONE);
    const Shape *post = &colliders_get(&fixture->sim.colliders, 0)->shape;
    float deepest_m = 0;
    int32_t cutting = 0;
    for (int32_t i = 0; i < 10 * SIM_HZ; i++) {
        fixture->in.pressed[ACT_ATTACK] = i % 45 == 0;
        const bool was_out = i > 0 && shape_gap(post, sword_of(fixture)->sweep.tip).gap_m > 0;
        step(fixture);
        const SwordSweep *s = &sword_of(fixture)->sweep;
        for (int32_t k = 0; k <= 20 && s->cutting && was_out; k++) {
            const Vec3 at = vec3_lerp(s->base, s->tip, (float)k / 20);
            const float before_m =
                shape_gap(post, vec3_lerp(s->prev_base, s->prev_tip, (float)k / 20)).gap_m;
            if (before_m > 0) {
                deepest_m = fmaxf(deepest_m, -shape_gap(post, at).gap_m);
            }
        }
        cutting += s->cutting;
    }
    CHECK(cutting > 30);
    CHECK(deepest_m < 0.005f);
}

/* a stone where the falling cut comes by, 1.24 m up: hit by the steel, it flies */
TEST_F(Fencer, stone_in_the_air_is_knocked_away_by_the_blade) {
    cut(fixture);
    for (int32_t i = 0; i < SIM_HZ; i++) {
        step(fixture);
    }
    cut(fixture);
    for (int32_t i = 0; i < 17; i++) {
        step(fixture);
    }
    const Vec3 her = fixture->sim.world.ents[0].pos;
    REQUIRE(stones_add(&fixture->sim.stones, &fixture->sim.bodies,
                       (Vec3){ her.x + 0.85f, her.y, 1.34f }, (Vec3){ 0, 0, 0 }));
    const BodyId stone = fixture->sim.stones.ids[0];
    float mps = 0;
    for (int32_t i = 0; i < 10; i++) {
        step(fixture);
        const Bodies *b = &fixture->sim.bodies;
        const Vec3 vel = { b->vel_x[stone], b->vel_y[stone], b->vel_z[stone] };
        mps = fmaxf(mps, vec3_len(vel));
    }
    CHECK_INT(sword_of(fixture)->last_strike.body, stone);
    CHECK(mps > 5 && mps < 15);
}

/* one that lies on a ledge just under the cut is struck down on it, and not into it */
TEST_F(Fencer, struck_stone_stays_above_the_ground) {
    const float radius_m = 0.05f;
    /* two steps on, all of the ledge is before her */
    sim_place_hero(&fixture->sim, (Vec2){ 127.45f, 128 });
    cut(fixture); /* the draw */
    for (int32_t i = 0; i < SIM_HZ; i++) {
        step(fixture);
    }
    cut(fixture);
    for (int32_t i = 0; i < 21; i++) {
        step(fixture);
    }
    Terrain *terrain = &fixture->sim.terrain;
    const SwordSweep *sweep = &sword_of(fixture)->sweep;
    const Vec3 by = vec3_sub(sweep->tip, sweep->prev_tip);
    const float ledge_m = sweep->tip.z + 1.2f * by.z;
    Vec3 at = vec3_add(vec3_lerp(sweep->base, sweep->tip, 0.8f), vec3_scale(by, 0.6f));
    at.z = ledge_m + radius_m;
    for (int32_t i = 0; i < MAP_POSTS * MAP_POSTS; i++) {
        terrain->height[i] = i % MAP_POSTS >= (int32_t)at.x ? ledge_m : 0;
    }
    terrain_update_height_bounds(terrain);
    Bodies *b = &fixture->sim.bodies;
    const BodyId stone =
        bodies_add(b, &(BodySpawn){ .pos = at, .radius_m = radius_m, .mass_kg = 1 });
    REQUIRE(stone != BODY_NONE);
    for (int32_t i = 0; i < 4 && sword_of(fixture)->steps_since_strike > 0; i++) {
        step(fixture);
    }
    CHECK_INT(sword_of(fixture)->last_strike.body, stone);
    CHECK(sword_of(fixture)->last_strike.normal.z > 0.3f);
    CHECK(b->pos_z[stone] > ledge_m + radius_m - 1e-4f);
}

/* what it hit took a part of the step, and she is so much later */
TEST_F(Fencer, light_stone_costs_the_blow_time) {
    cut(fixture);
    for (int32_t i = 0; i < 17; i++) {
        step(fixture);
    }
    const Vec3 her = fixture->sim.world.ents[0].pos;
    bodies_add(&fixture->sim.bodies, &(BodySpawn){ .pos = { her.x + 1, her.y, 1 },
                                                   .vel_mps = { 0, 0, 0.5f },
                                                   .radius_m = 0.12f,
                                                   .mass_kg = 0.05f });
    REQUIRE(come_to_strike(fixture, STRIKE_KNOCKED));
    const HeroSword *sword = sword_of(fixture);
    CHECK(sword->last_strike.share < 1);
    CHECK_NEAR(fixture->twin.sword.time_s - sword->time_s,
               (1 - sword->last_strike.share) * SIM_DT_S, 1e-5);
}
