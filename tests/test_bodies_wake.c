/* bodies that sleep: what wakes them, what may lie beside them, and no sleep inside anything */
#include <math.h>

#include "bodies_yard.h"

static BodyId add_walker(Yard *yard, Vec3 at);
static void run_with_walker(Yard *yard, BodyId walker, float east_mps, int32_t steps);

/* a pool whose bodies do not meet wakes too when a collider is taken away */
TEST_F(BodiesFixture, stones_that_ignore_each_other_fall_when_their_block_is_gone) {
    Colliders colliders;
    REQUIRE(colliders_init(&colliders, 1));
    Shape block = shape_wall((Vec3){ FIXTURE_X_M, FIXTURE_Y_M, 0 }, (Vec2){ 1, 1 }, 1);
    ColliderId id = colliders_add(&colliders, &block, &SURFACE_WOOD);
    BodySpawn stone = fixture_stone(1);
    bodies_add(&fixture->bodies, &stone);
    BodySurroundings around = { &fixture->ground, &fixture->surface, &colliders };
    for (int32_t i = 0; i < 6 * SIM_HZ; i++) {
        if (i == 2 * SIM_HZ) {
            CHECK_INT(fixture->bodies.awake_count, 0);
            colliders_remove(&colliders, id);
        }
        bodies_step(&fixture->bodies, &around, SIM_DT_S);
    }
    colliders_shutdown(&colliders);
    CHECK_NEAR(fixture->bodies.pos_z[0], STONE_RADIUS_M, 1e-5);
}

/* put into the gap between a wall of 1 cm and a sleeping stone, three centimetres too narrow for
 * it: it cannot give way, so the sleeper has to wake and make room */
TEST_F(Yard, a_stone_squeezed_against_a_wall_makes_the_sleeper_give_way) {
    stand(fixture, shape_wall((Vec3){ 19.995f, 20, 0 }, (Vec2){ 0.005f, 2 }, 1), &SURFACE_WOOD);
    BodyId sleeper = throw_stone(fixture, (Vec3){ 20.12f, 20, R }, (Vec3){ 0, 0, 0 });
    run(fixture, SIM_HZ);
    REQUIRE(fixture->base.bodies.flags[sleeper] & BODY_ASLEEP);
    BodyId squeezed = throw_stone(fixture, (Vec3){ 20.05f, 20, R }, (Vec3){ 0, 0, 0 });
    run(fixture, 2 * SIM_HZ);
    CHECK_INT(fixture->base.bodies.awake_count, 0);
    CHECK(gap_between(&fixture->base.bodies, sleeper, squeezed) > -OVERLAP_LIMIT_M);
    CHECK(position(&fixture->base.bodies, squeezed).x > 20.05f - 1e-3f);
}

TEST_F(Yard, a_sleeper_wakes_when_it_is_put_back) {
    const BodyId stone = throw_stone(fixture, (Vec3){ 20, 20, R }, (Vec3){ 0, 0, 0 });
    run(fixture, 2 * SIM_HZ);
    REQUIRE(fixture->base.bodies.flags[stone] & BODY_ASLEEP);
    bodies_put_back(&fixture->base.bodies, stone, 0.5f);
    CHECK_INT(fixture->base.bodies.awake_count, 1);
}

TEST_F(Yard, a_blow_wakes_a_sleeper_and_what_lies_on_it) {
    BodyId low = throw_stone(fixture, (Vec3){ 20, 20, R }, (Vec3){ 0, 0, 0 });
    BodyId top = throw_stone(fixture, (Vec3){ 20, 20, 3 * R }, (Vec3){ 0, 0, 0 });
    run(fixture, 2 * SIM_HZ);
    REQUIRE(fixture->base.bodies.awake_count == 0);
    throw_stone(fixture, (Vec3){ 19, 20, 0.055f }, (Vec3){ 15, 0, 0 });
    run(fixture, 10);
    const Bodies *b = &fixture->base.bodies;
    CHECK(velocity(b, low).x > 5);
    CHECK(!(b->flags[top] & BODY_ASLEEP));
    run(fixture, 10 * SIM_HZ);
    CHECK_NEAR(position(b, top).z, R, 1e-3);
}

/* drawn away sideways at 0.2 m/s: what lies on it must not stay asleep in the air */
TEST_F(Yard, a_sleeper_wakes_when_what_it_lies_on_moves_off) {
    BodyId low = throw_stone(fixture, (Vec3){ 20, 20, R }, (Vec3){ 0, 0, 0 });
    BodyId top = throw_stone(fixture, (Vec3){ 20, 20, 3 * R }, (Vec3){ 0, 0, 0 });
    Bodies *b = &fixture->base.bodies;
    run(fixture, 2 * SIM_HZ);
    REQUIRE(b->awake_count == 0);
    bodies_set_velocity(b, low, (Vec3){ 0.2f, 0, 0 });
    run(fixture, 1);
    CHECK(!(b->flags[top] & BODY_ASLEEP));
}

TEST_F(Yard, waking_near_a_place_reaches_every_body_that_touches_the_circle) {
    BodyId in = throw_stone(fixture, (Vec3){ 20.52f, 20, R }, (Vec3){ 0, 0, 0 });
    BodyId out = throw_stone(fixture, (Vec3){ 20, 20.57f, R }, (Vec3){ 0, 0, 0 });
    run(fixture, 2 * SIM_HZ);
    bodies_wake_near(&fixture->base.bodies, (Vec2){ 20, 20 }, 0.5f);
    CHECK(!(fixture->base.bodies.flags[in] & BODY_ASLEEP));
    CHECK(fixture->base.bodies.flags[out] & BODY_ASLEEP);
}

TEST_F(Yard, taking_away_the_support_wakes_what_lay_on_it) {
    ColliderId block =
        stand(fixture, shape_wall((Vec3){ 20, 20, 0 }, (Vec2){ 1, 1 }, 1), &SURFACE_WOOD);
    BodyId low = throw_stone(fixture, (Vec3){ 20, 20, 1 + R }, (Vec3){ 0, 0, 0 });
    BodyId top = throw_stone(fixture, (Vec3){ 20, 20, 1 + 3 * R }, (Vec3){ 0, 0, 0 });
    run(fixture, 2 * SIM_HZ);
    Bodies *b = &fixture->base.bodies;
    REQUIRE(b->awake_count == 0);
    bodies_remove(b, low);
    run(fixture, 60);
    CHECK_NEAR(position(b, top).z, 1 + R, 0.02);
    run(fixture, 2 * SIM_HZ);
    REQUIRE(b->awake_count == 0);
    colliders_remove(&fixture->colliders, block);
    run(fixture, 2 * SIM_HZ);
    CHECK_NEAR(position(b, top).z, R, 1e-3);
}

/* Neither the sleeper nor the one that is carried gives way, so no push can be worked out between
 * them. From every distance at which they touch. */
TEST_F(Yard, a_stone_can_sleep_against_a_body_that_is_carried) {
    Bodies *b = &fixture->base.bodies;
    BodyId walker = add_walker(fixture, (Vec3){ 20, 20, 0.3f });
    for (int32_t i = 0; i < 12; i++) {
        /* at her feet the two round ends touch on a slant: 0.35 apart, 0.25 of it upwards */
        float out_m = sqrtf(0.35f * 0.35f - 0.25f * 0.25f) + 1e-4f * (float)(i - 2);
        BodyId stone = throw_stone(fixture, (Vec3){ 20 + out_m, 20, R }, (Vec3){ 0, 0, 0 });
        run_with_walker(fixture, walker, 0, 2 * SIM_HZ);
        CHECK(b->flags[stone] & BODY_ASLEEP);
        CHECK(isfinite(b->pos_x[stone]) && isfinite(b->vel_x[stone]));
        run_with_walker(fixture, walker, 3, 10);
        CHECK(b->vel_x[stone] > 1);
        bodies_remove(b, stone);
    }
}

/* 184 stones rolled at her on short grass, eight at a time, so slowly that they stop at her feet;
 * then she walks through them. (A game of four minutes had spoilt some in every second try.) */
TEST_F(Yard, stones_that_stop_at_her_feet_stay_stones) {
    Bodies *b = &fixture->base.bodies;
    fixture->base.props = SURFACE_SHORT_GRASS;
    BodyId walker = add_walker(fixture, (Vec3){ 20, 20, 0.3f });
    int32_t at_her_feet = 0, spoilt = 0;
    for (int32_t rolled = 0; rolled < 184;) {
        BodyId ids[8];
        int32_t count = 0;
        for (; count < 8 && rolled < 184; count++, rolled++) {
            float angle = TAU_F * (float)count / 8, mps = 1.1f + 0.001f * (float)rolled;
            Vec3 from = { 20 + 0.8f * cosf(angle), 20 + 0.8f * sinf(angle), R };
            ids[count] =
                throw_stone(fixture, from, (Vec3){ -mps * cosf(angle), -mps * sinf(angle), 0 });
        }
        run_with_walker(fixture, walker, 0, 3 * SIM_HZ);
        for (int32_t i = 0; i < count; i++) {
            at_her_feet += hypotf(b->pos_x[ids[i]] - 20, b->pos_y[ids[i]] - 20) < 0.3f;
        }
        run_with_walker(fixture, walker, 3, SIM_HZ / 2);
        for (int32_t i = 0; i < count; i++) {
            Vec3 at = position(b, ids[i]);
            spoilt += !(fabsf(at.x - 20) < 9 && fabsf(at.y - 20) < 9 && at.z > R - 1e-3f);
            bodies_remove(b, ids[i]);
        }
    }
    CHECK(at_her_feet > 150);
    CHECK_INT(spoilt, 0);
}

/* The round end of her body rides up on a stone and presses it to the ground: no blow gets it out
 * of her way at once. It is pushed along, and the meetings of the step still come to an end. */
TEST_F(Yard, a_stone_under_her_foot_does_not_use_up_the_step) {
    Bodies *b = &fixture->base.bodies;
    BodyId walker = add_walker(fixture, (Vec3){ 20, 20, 0.3f });
    BodyId stones[3];
    for (int32_t i = 0; i < 3; i++) {
        stones[i] =
            throw_stone(fixture, (Vec3){ 20.4f, 19.9f + 0.1f * (float)i, R }, (Vec3){ 0, 0, 0 });
    }
    run_with_walker(fixture, walker, 3, SIM_HZ);
    CHECK_INT(b->dropped_meetings, 0);
    for (int32_t i = 0; i < 3; i++) {
        CHECK(position(b, stones[i]).x > 21);
    }
}

/* at 3 cm a second, slower than what counts as sleep */
TEST_F(Yard, a_body_carried_ever_so_slowly_pushes_a_sleeper_along) {
    Bodies *b = &fixture->base.bodies;
    BodySpawn walker = body_spawn_sphere((Vec3){ 20, 20, R }, R, 55);
    walker.kinematic = true;
    BodyId id = bodies_add(b, &walker);
    BodyId stone = throw_stone(fixture, (Vec3){ 20.11f, 20, R }, (Vec3){ 0, 0, 0 });
    run(fixture, SIM_HZ);
    REQUIRE(b->flags[stone] & BODY_ASLEEP);
    const float each_step_m = 0.03f * SIM_DT_S;
    for (int32_t i = 0; i < 10 * SIM_HZ; i++) {
        float x = 20 + each_step_m * (float)i;
        bodies_carry(b, id, (Vec3){ x, 20, R }, (Vec3){ x + each_step_m, 20, R }, SIM_DT_S);
        run(fixture, 1);
    }
    CHECK(gap_between(b, id, stone) > -OVERLAP_LIMIT_M);
    CHECK(position(b, stone).x > 20.39f);
}

/* A block 1 m wide and 0.5 high appears on sleeping stones. Wherever one lies it comes out, at the
 * side or on top, and never through the earth: with the block's foot on the ground, or under it. */
TEST_F(Yard, a_stone_that_a_new_block_covers_comes_out_of_it) {
    const Bodies *b = &fixture->base.bodies;
    for (int32_t i = 0; i < 24; i++) {
        float x = 20 + 0.09f * (float)(i % 6), foot_m = i < 12 ? 0 : -0.5f;
        float lies_m = i % 12 < 6 ? R : 0.3f; /* on the ground, or on a thin post */
        Shape post = shape_post((Vec3){ x, 20, -1 }, 0.02f, 1 + lies_m - R - 1e-3f);
        ColliderId under = stand(fixture, post, &SURFACE_WOOD);
        BodyId id = throw_stone(fixture, (Vec3){ x, 20, lies_m }, (Vec3){ 0, 0, 0 });
        run(fixture, SIM_HZ);
        CHECK(b->flags[id] & BODY_ASLEEP);
        colliders_remove(&fixture->colliders, under);
        Shape block = shape_wall((Vec3){ 20, 20, foot_m }, (Vec2){ 0.5f, 0.5f }, 0.5f - foot_m);
        ColliderId cover = stand(fixture, block, &SURFACE_WOOD);
        float lowest_m = R;
        for (int32_t k = 0; k < 4 * SIM_HZ; k++) {
            run(fixture, 1);
            lowest_m = fminf(lowest_m, position(b, id).z);
        }
        CHECK(shape_gap(&block, position(b, id)).gap_m > 0.95f * R);
        CHECK_NEAR(lowest_m, R, 1e-6);
        CHECK(b->flags[id] & BODY_ASLEEP);
        bodies_remove(&fixture->base.bodies, id);
        colliders_remove(&fixture->colliders, cover);
    }
}

/* the hero's capsule, carried */
static BodyId add_walker(Yard *yard, Vec3 at) {
    BodySpawn walker = body_spawn_sphere(at, 0.3f, 55);
    walker.height_m = 1.7f;
    walker.restitution = 0.1f;
    walker.friction = 0.5f;
    walker.kinematic = true;
    return bodies_add(&yard->base.bodies, &walker);
}

/* from (20, 20) */
static void run_with_walker(Yard *yard, BodyId walker, float east_mps, int32_t steps) {
    for (int32_t i = 0; i < steps; i++) {
        float x = 20 + east_mps * SIM_DT_S * (float)i;
        Vec3 from = { x, 20, 0.3f }, to = { x + east_mps * SIM_DT_S, 20, 0.3f };
        bodies_carry(&yard->base.bodies, walker, from, to, SIM_DT_S);
        run(yard, 1);
    }
}
