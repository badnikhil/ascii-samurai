/* bodies at rest on and against colliders and each other: what stands, what falls, what wakes, and
 * no energy from nothing */
#include <math.h>
#include <stdio.h>

#include "bodies_meetings.h"
#include "bodies_yard.h"
#include "rng.h"

#define RAIN 100
#define OVERLAP_LIMIT_M 2.5e-3f /* a twentieth of a radius */
#define HEAP_PEN_M 0.6f         /* half its width */

static float gap_between(const Bodies *b, BodyId one, BodyId other);
static float deepest_overlap_m(const Yard *yard);
static float pyramid_top_after_5_s(Yard *yard, float friction);
static void rain_into_a_pen(Yard *yard, uint32_t seed);

/* a pool whose bodies do not meet still meets the colliders */
TEST_F(BodiesFixture, stones_that_ignore_each_other_lie_on_a_block_in_one_place) {
    Colliders colliders;
    REQUIRE(colliders_init(&colliders, 1));
    Shape block = shape_wall((Vec3){ FIXTURE_X_M, FIXTURE_Y_M, 0 }, (Vec2){ 1, 1 }, 1);
    colliders_add(&colliders, &block, &SURFACE_WOOD);
    BodySpawn stone = fixture_stone(1.5f);
    bodies_add(&fixture->bodies, &stone);
    bodies_add(&fixture->bodies, &stone);
    BodySurroundings around = { &fixture->ground, &fixture->surface, &colliders };
    for (int32_t i = 0; i < 4 * SIM_HZ; i++) {
        bodies_step(&fixture->bodies, &around, SIM_DT_S);
    }
    colliders_shutdown(&colliders);
    CHECK_INT(fixture->bodies.awake_count, 0);
    CHECK_NEAR(fixture->bodies.pos_z[0], 1 + STONE_RADIUS_M, 2 * SHAPE_SINK_M);
    CHECK_NEAR(fixture->bodies.pos_z[1], 1 + STONE_RADIUS_M, 2 * SHAPE_SINK_M);
}

TEST_F(Yard, a_stone_dropped_on_a_block_comes_to_rest_on_it_and_sleeps) {
    stand(fixture, shape_wall((Vec3){ 20, 20, 0 }, (Vec2){ 0.5f, 0.5f }, 1), &SURFACE_WOOD);
    BodyId id = throw_stone(fixture, (Vec3){ 20, 20, 2 }, (Vec3){ 0.3f, 0, 0 });
    run(fixture, 4 * SIM_HZ);
    const Bodies *b = &fixture->base.bodies;
    CHECK(b->flags[id] & BODY_ASLEEP);
    CHECK(!bodies_is_grounded(b, id));
    CHECK_NEAR(position(b, id).z, 1 + R, 2 * SHAPE_SINK_M);
    /* the same fall on ground of the same stuff ends as far away */
    CHECK(position(b, id).x > 20.1f);
    CHECK(position(b, id).x < 20.5f);
}

/* It rolls down a slope of 11 degrees against a post and stays there, not in it. */
TEST_F(Yard, a_stone_that_rolls_against_a_post_rests_against_it) {
    fixture_incline(&fixture->base, -0.2f);
    stand(fixture, shape_post((Vec3){ 25, 20, -10 }, 0.15f, 20), &SURFACE_WOOD);
    BodyId id = throw_stone(fixture, (Vec3){ 22, 20, -4.4f + R }, (Vec3){ 0, 0, 0 });
    run(fixture, 15 * SIM_HZ);
    const Bodies *b = &fixture->base.bodies;
    CHECK(b->flags[id] & BODY_ASLEEP);
    CHECK_NEAR(position(b, id).x, 25 - 0.15f - R, 5e-4);
    CHECK_NEAR(position(b, id).y, 20, 1e-3);
}

/* 10 s against a wall, pushed with twice its weight */
TEST_F(Yard, a_stone_pushed_against_a_wall_stays_out_of_it) {
    stand(fixture, shape_wall((Vec3){ 21, 20, 0 }, (Vec2){ 0.1f, 2 }, 2), &SURFACE_WOOD);
    BodyId id = throw_stone(fixture, (Vec3){ 20, 20, R }, (Vec3){ 0, 0, 0 });
    float deepest_m = 0;
    for (int32_t i = 0; i < 10 * SIM_HZ; i++) {
        Vec3 push_ns = { 2 * MASS_KG * GRAVITY_MPS2 * SIM_DT_S, 0, 0 };
        bodies_apply_impulse(&fixture->base.bodies, id, push_ns);
        run(fixture, 1);
        float to_wall_m = 20.9f - R - position(&fixture->base.bodies, id).x;
        deepest_m = fmaxf(deepest_m, -to_wall_m);
    }
    CHECK(position(&fixture->base.bodies, id).x > 20.9f - R - 1e-3f);
    CHECK(deepest_m < 1e-3f);
}

TEST_F(Yard, a_column_of_three_stands_and_sleeps) {
    for (int32_t i = 0; i < 3; i++) {
        throw_stone(fixture, (Vec3){ 20, 20, R + 2 * R * (float)i }, (Vec3){ 0, 0, 0 });
    }
    run(fixture, 3 * SIM_HZ);
    CHECK_INT(fixture->base.bodies.awake_count, 0);
    CHECK_NEAR(position(&fixture->base.bodies, 2).z, 5 * R, 1e-3);
}

/* Two balls on rough ground, touching, and one on top of them. The line from a lower one's foot to
 * its contact with the top one leans 15 degrees from that contact's normal, so the pile stands
 * exactly when the friction between the balls is above tan 15 = 0.268. */
TEST_F(Yard, three_balls_stand_when_friction_beats_the_tangent_of_15_degrees) {
    const float standing_m = R + R * sqrtf(3);
    CHECK_NEAR(pyramid_top_after_5_s(fixture, 0.25f), R, 1e-3);
    CHECK_NEAR(pyramid_top_after_5_s(fixture, 0.28f), standing_m, 1e-3);
}

/* A hundred stones rain into a pen: in every step the energy may rise by no more than what mends
 * the last tenth of a millimetre, over every second it falls. In the end all sleep, none in
 * another, none outside. */
TEST_F(Yard, a_heap_settles_without_energy_from_nothing) {
    rain_into_a_pen(fixture, 3);
    const Bodies *b = &fixture->base.bodies;
    double before = energy_of_all_j(b), most_gained = 0, start = before;
    for (int32_t second = 0; second < 6; second++) {
        double at_start = before;
        for (int32_t i = 0; i < SIM_HZ; i++) {
            run(fixture, 1);
            double now = energy_of_all_j(b);
            most_gained = fmax(most_gained, (now - before) / start);
            before = now;
        }
        CHECK(before <= at_start * (1 + 1e-6));
    }
    CHECK(most_gained < 2e-4);
    CHECK_INT(b->awake_count, 0);
    CHECK_INT(b->dropped_meetings, 0);
    CHECK(deepest_overlap_m(fixture) < OVERLAP_LIMIT_M);
    int32_t outside = 0;
    for (BodyId id = 0; id < RAIN; id++) {
        outside += fabsf(b->pos_x[id] - 20) > HEAP_PEN_M || fabsf(b->pos_y[id] - 20) > HEAP_PEN_M;
    }
    CHECK_INT(outside, 0);
    printf(
        "  bodies: heap of %d asleep, overlap %.5f m, most gained in a step %.1e of its energy\n",
        RAIN, (double)deepest_overlap_m(fixture), most_gained);
}

/* put into the gap between a wall and a sleeping stone, three centimetres too narrow for it: it
 * cannot give way, so the sleeper has to wake and make room */
TEST_F(Yard, a_stone_squeezed_against_a_wall_makes_the_sleeper_give_way) {
    stand(fixture, shape_wall((Vec3){ 19.9f, 20, 0 }, (Vec2){ 0.1f, 2 }, 1), &SURFACE_WOOD);
    BodyId sleeper = throw_stone(fixture, (Vec3){ 20.12f, 20, R }, (Vec3){ 0, 0, 0 });
    run(fixture, SIM_HZ);
    REQUIRE(fixture->base.bodies.flags[sleeper] & BODY_ASLEEP);
    BodyId squeezed = throw_stone(fixture, (Vec3){ 20.05f, 20, R }, (Vec3){ 0, 0, 0 });
    run(fixture, 2 * SIM_HZ);
    CHECK_INT(fixture->base.bodies.awake_count, 0);
    CHECK(gap_between(&fixture->base.bodies, sleeper, squeezed) > -OVERLAP_LIMIT_M);
    CHECK(position(&fixture->base.bodies, squeezed).x > 20.05f - 1e-3f);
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
    bodies_wake_near(b, (Vec2){ 20, 20 }, 2);
    run(fixture, 2 * SIM_HZ);
    CHECK_NEAR(position(b, top).z, R, 1e-3);
}

TEST_F(Yard, the_same_heap_ends_in_the_same_state) {
    rain_into_a_pen(fixture, 5);
    run(fixture, 2 * SIM_HZ);
    uint32_t first = bodies_hash(&fixture->base.bodies);
    yard_teardown(fixture);
    REQUIRE(yard_setup(fixture));
    rain_into_a_pen(fixture, 5);
    run(fixture, 2 * SIM_HZ);
    CHECK(bodies_hash(&fixture->base.bodies) == first);
    CHECK_GOLDEN("heap_after_2_s", first);
}

/* The grid lists neighbours in the order in which they came; what happens must not follow it. A
 * ball on three sleeping ones is struck and wakes all three at once. */
TEST_F(Yard, the_past_of_the_search_grid_does_not_matter) {
    const float side_m = 2 * R / sqrtf(3), top_m = R + 2 * R * sqrtf(2.0f / 3);
    uint32_t hashes[2];
    for (int32_t i = 0; i < 2; i++) {
        Bodies *b = &fixture->base.bodies;
        for (int32_t k = 0; k < 3; k++) {
            float angle = TAU_F * (float)k / 3;
            Vec3 at = { 21 + side_m * cosf(angle), 21 + side_m * sinf(angle), R };
            throw_stone(fixture, at, (Vec3){ 0, 0, 0 });
        }
        throw_stone(fixture, (Vec3){ 21, 21, top_m }, (Vec3){ 0, 0, 0 });
        run(fixture, 2 * SIM_HZ);
        REQUIRE(b->awake_count == 0);
        for (BodyId k = 0; k < 4; k++) { /* the same cells, the lists the other way round */
            BodyId id = i == 0 ? k : 3 - k;
            CHECK(cell_grid_move(&b->near, id, b->near.boxes[id]));
        }
        throw_stone(fixture, (Vec3){ 21, 21.02f, 1 }, (Vec3){ 0, 0, -20 });
        run(fixture, 10);
        CHECK_INT(b->awake_count, 5);
        hashes[i] = bodies_hash(b);
        yard_teardown(fixture);
        REQUIRE(yard_setup(fixture));
    }
    CHECK_INT(hashes[1], hashes[0]);
}

/* what a contact carried decides where the next step starts from, so the hash has to know it */
TEST_F(Yard, hash_sees_the_height_of_a_capsule_and_a_load_on_a_contact) {
    Bodies *b = &fixture->base.bodies;
    throw_stone(fixture, (Vec3){ 20, 20, R }, (Vec3){ 0, 0, 0 });
    throw_stone(fixture, (Vec3){ 20, 20, 3 * R }, (Vec3){ 0, 0, 0 });
    run(fixture, 5);
    uint32_t before = bodies_hash(b);
    b->shaft_m[0] = 0.5f;
    CHECK(bodies_hash(b) != before);
    b->shaft_m[0] = 0;
    CHECK(bodies_hash(b) == before);
    REQUIRE(b->meetings->load_count > 0);
    b->meetings->loads[0].press_ns += 0.125f;
    CHECK(bodies_hash(b) != before);
    bodies_remove(b, 1); /* whoever gets its slot next does not take over what it carried */
    for (int32_t i = 0; i < b->meetings->load_count; i++) {
        const Load *load = &b->meetings->loads[i];
        CHECK((load->a != 1 && load->key != 1) || load->press_ns == 0);
    }
}

static float gap_between(const Bodies *b, BodyId one, BodyId other) {
    return vec3_len(vec3_sub(position(b, one), position(b, other))) - b->radius_m[one] -
           b->radius_m[other];
}

static float deepest_overlap_m(const Yard *yard) {
    const Bodies *b = &yard->base.bodies;
    float deepest_m = 0;
    for (BodyId one = 0; one < b->slot_end; one++) {
        for (BodyId other = 0; other < one; other++) {
            deepest_m = fmaxf(deepest_m, -gap_between(b, one, other));
        }
    }
    return deepest_m;
}

static float pyramid_top_after_5_s(Yard *yard, float friction) {
    const Vec3 at[] = { { 20 - R, 20, R }, { 20 + R, 20, R }, { 20, 20, R + R * sqrtf(3) } };
    yard->base.props = (SurfaceProps){ .friction = 1, .restitution = 0, .rolling_resistance = 0 };
    BodyId ids[3];
    for (int32_t i = 0; i < 3; i++) {
        ids[i] = throw_stone(yard, at[i], (Vec3){ 0, 0, 0 });
        yard->base.bodies.friction[ids[i]] = friction;
    }
    run(yard, 5 * SIM_HZ);
    float top_m = position(&yard->base.bodies, ids[2]).z;
    for (int32_t i = 0; i < 3; i++) {
        bodies_remove(&yard->base.bodies, ids[i]);
    }
    return top_m;
}

static void rain_into_a_pen(Yard *yard, uint32_t seed) {
    const float wide = HEAP_PEN_M + 0.1f, thin = 0.05f, out = HEAP_PEN_M + thin;
    stand(yard, shape_wall((Vec3){ 20, 20 - out, -1 }, (Vec2){ wide, thin }, 5), &SURFACE_WOOD);
    stand(yard, shape_wall((Vec3){ 20, 20 + out, -1 }, (Vec2){ wide, thin }, 5), &SURFACE_WOOD);
    stand(yard, shape_wall((Vec3){ 20 - out, 20, -1 }, (Vec2){ thin, wide }, 5), &SURFACE_WOOD);
    stand(yard, shape_wall((Vec3){ 20 + out, 20, -1 }, (Vec2){ thin, wide }, 5), &SURFACE_WOOD);
    Rng rng;
    rng_seed(&rng, seed);
    for (int32_t i = 0; i < RAIN; i++) {
        float x = 19.6f + 0.2f * (float)(i % 5) + 0.02f * rng_unit(&rng);
        float y = 19.6f + 0.2f * (float)(i / 5 % 5) + 0.02f * rng_unit(&rng);
        throw_stone(yard, (Vec3){ x, y, 0.3f + 0.15f * (float)(i / 25) }, (Vec3){ 0, 0, 0 });
    }
}
