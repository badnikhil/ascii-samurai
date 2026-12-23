/* bodies at rest on and against colliders and each other: what stands, what falls, and no
 * energy from nothing */
#include <math.h>
#include <stdio.h>

#include "bodies_meetings.h"
#include "bodies_yard.h"
#include "rng.h"

#define RAIN 100
#define HEAP_PEN_M 0.6f /* half its width */

static const SurfaceProps FRICTIONLESS = { .friction = 0,
                                           .restitution = 1,
                                           .rolling_resistance = 0 };

typedef struct {
    int32_t of[3];
} BodyOrder;

static float deepest_overlap_m(const Yard *yard);
static float lowest_of_all_m(const Bodies *b);
static float pyramid_top_after_5_s(Yard *yard, float friction);
static float pyramid_of(Yard *yard, float friction, BodyOrder order);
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

/* On wood, away from the edges, with the contact lasting all the way. The coefficients are the
 * wood's: friction mu 0.4, rolling resistance c 0.02. */
TEST_F(Yard, on_a_wooden_top_a_ball_rolls_and_a_block_slides_as_far_as_worked_out) {
    const float g = GRAVITY_MPS2, mu = SURFACE_WOOD.friction, c = SURFACE_WOOD.rolling_resistance;
    stand(fixture, shape_wall((Vec3){ 22, 20, 0 }, (Vec2){ 3, 3 }, 1), &SURFACE_WOOD);
    Bodies *b = &fixture->base.bodies;
    BodySpawn ball = body_spawn_sphere((Vec3){ 20, 20, 1 + R }, R, MASS_KG), block = ball;
    ball.vel_mps.x = 0.5f;
    ball.spin_rad_s.y = 0.5f / R;
    block.pos.y += 1;
    block.height_m = 4 * R;
    block.vel_mps.x = 2;
    BodySpawn top = ball;
    top.pos.y -= 1;
    top.vel_mps.x = 0;
    top.spin_rad_s = (Vec3){ 0, 0, 20 };
    BodyId rolls = bodies_add(b, &ball), slides = bodies_add(b, &block),
           turns = bodies_add(b, &top);
    run(fixture, SIM_HZ / 2);
    /* a disc of friction of radius c R under it: 2/3 mu m g c R against 2/5 m R^2 */
    CHECK_NEAR(b->spin_z[turns], 20 - 5.0f / 3 * mu * g * c / R * 0.5f, 0.05);
    run(fixture, 8 * SIM_HZ);
    CHECK_REL(position(b, rolls).x - 20, 0.7f * 0.5f * 0.5f / (c * g), 0.01);
    CHECK_REL(position(b, slides).x - 20, 2 * 2 / (2 * mu * g), 0.01);
    CHECK_INT(b->awake_count, 0);
}

/* the contact is taken up while there is still a gap, and the gap closes */
TEST_F(Yard, a_stone_set_down_a_hair_above_a_block_comes_to_lie_on_it) {
    stand(fixture, shape_wall((Vec3){ 20, 20, 0 }, (Vec2){ 1, 1 }, 1), &SURFACE_WOOD);
    BodyId id = throw_stone(fixture, (Vec3){ 20, 20, 1 + R + 8e-4f }, (Vec3){ 0, 0, 0 });
    run(fixture, SIM_HZ);
    CHECK_NEAR(position(&fixture->base.bodies, id).z, 1 + R, SHAPE_SINK_M);
}

/* The relaxation is short, and good enough only because it goes on from the last step: a column of
 * six, and twenty times the weight on two others. More than that it does not hold: bodies.h. */
TEST_F(Yard, a_column_of_six_and_a_heavy_ball_on_two_light_ones_stand) {
    for (int32_t i = 0; i < 6; i++) {
        throw_stone(fixture, (Vec3){ 20, 20, R + 2 * R * (float)i }, (Vec3){ 0, 0, 0 });
        if (i < 3) {
            BodySpawn ball =
                body_spawn_sphere((Vec3){ 21, 20, R + 2 * R * (float)i }, R, i < 2 ? 1 : 20);
            ball.restitution = 0.5f;
            bodies_add(&fixture->base.bodies, &ball);
        }
    }
    run(fixture, 3 * SIM_HZ);
    CHECK_INT(fixture->base.bodies.awake_count, 0);
    CHECK_NEAR(position(&fixture->base.bodies, 8).z, 11 * R, 3e-3);
    CHECK_NEAR(position(&fixture->base.bodies, 5).z, 5 * R, 4e-3);
}

/* Two set 4 cm into each other at 45 degrees, one of them at a wall of 1 cm. They are moved apart
 * by a fifth of a radius each in the first step: the one at the wall only along it, by 1 cm /
 * sqrt 2. */
TEST_F(Yard, overlap_is_mended_along_a_wall_and_not_into_it) {
    stand(fixture, shape_wall((Vec3){ 19.995f, 20, 0 }, (Vec2){ 0.005f, 2 }, 3), &FRICTIONLESS);
    const float each_way_m = (2 * R - 0.04f) / sqrtf(2);
    BodyId at_wall = add_elastic(fixture, (Vec3){ 20 + R, 20, 2 }, (Vec3){ 0, 0, 0 });
    BodyId other =
        add_elastic(fixture, (Vec3){ 20 + R + each_way_m, 20 + each_way_m, 2 }, (Vec3){ 0, 0, 0 });
    run(fixture, 1);
    const Bodies *b = &fixture->base.bodies;
    CHECK_NEAR(position(b, at_wall).x, 20 + R, 2 * SHAPE_SINK_M);
    CHECK_NEAR(position(b, at_wall).y, 20 - 0.01f / sqrtf(2), 1e-4);
    CHECK_NEAR(position(b, other).x, 20 + R + each_way_m + 0.01f / sqrtf(2), 1e-4);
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
    /* the same three with the top one first, and with the top one in a slot used before: which of
     * two is the first in a contact must not matter */
    CHECK_NEAR(pyramid_of(fixture, 0.25f, (BodyOrder){ { 2, 0, 1 } }), R, 1e-3);
    CHECK_NEAR(pyramid_of(fixture, 0.28f, (BodyOrder){ { 2, 0, 1 } }), standing_m, 1e-3);
    BodyId low_slot = throw_stone(fixture, (Vec3){ 50, 50, R }, (Vec3){ 0, 0, 0 });
    BodyId held[2] = { throw_stone(fixture, (Vec3){ 51, 50, R }, (Vec3){ 0, 0, 0 }),
                       throw_stone(fixture, (Vec3){ 52, 50, R }, (Vec3){ 0, 0, 0 }) };
    bodies_remove(&fixture->base.bodies, low_slot);
    bodies_remove(&fixture->base.bodies, held[0]);
    bodies_remove(&fixture->base.bodies, held[1]); /* reused last in, first out: 2, 1, 0 */
    CHECK_NEAR(pyramid_of(fixture, 0.25f, (BodyOrder){ { 0, 1, 2 } }), R, 1e-3);
    CHECK_NEAR(pyramid_of(fixture, 0.28f, (BodyOrder){ { 0, 1, 2 } }), standing_m, 1e-3);
}

/* A hundred stones rain into a pen: in every step the energy may rise by no more than what mends
 * the last tenth of a millimetre, over every second it falls. In the end all sleep, none in
 * another, none outside. */
TEST_F(Yard, a_heap_settles_without_energy_from_nothing) {
    rain_into_a_pen(fixture, 3);
    const Bodies *b = &fixture->base.bodies;
    double before = energy_of_all_j(b), most_gained = 0, start = before;
    float lowest_m = R;
    for (int32_t second = 0; second < 6; second++) {
        double at_start = before;
        for (int32_t i = 0; i < SIM_HZ; i++) {
            run(fixture, 1);
            double now = energy_of_all_j(b);
            lowest_m = fminf(lowest_m, lowest_of_all_m(b));
            most_gained = fmax(most_gained, (now - before) / start);
            before = now;
        }
        CHECK(before <= at_start * (1 + 1e-6));
    }
    CHECK_NEAR(lowest_m, R, 1e-6); /* none pressed into the ground, at the end of any step */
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

/* Stones of 3 to 8 cm, up to 19 times each other's mass. On landing none may swallow another. */
TEST_F(Yard, a_heap_of_unequal_stones_does_not_swallow_the_small_ones) {
    rain_into_a_pen(fixture, 1);
    Bodies *b = &fixture->base.bodies;
    Rng rng;
    rng_seed(&rng, 9);
    for (BodyId id = RAIN / 2; id < RAIN; id++) {
        bodies_remove(b, id);
    }
    for (BodyId id = 0; id < RAIN / 2; id++) {
        Vec3 at = position(b, id);
        bodies_remove(b, id);
        at.z = 0.3f + 0.17f * (float)(id / 25);
        float radius_m = 0.03f + 0.05f * rng_unit(&rng);
        BodySpawn stone = body_spawn_sphere(at, radius_m, 11200 * radius_m * radius_m * radius_m);
        stone.restitution = 0.8f;
        stone.friction = 0.65f;
        bodies_add(b, &stone);
    }
    float deepest = 0;
    for (int32_t i = 0; i < 5 * SIM_HZ; i++) {
        run(fixture, 1);
        deepest = fmaxf(deepest, deepest_overlap_m(fixture) / 0.03f);
    }
    CHECK(deepest < 0.3f);
    CHECK_INT(b->awake_count, 0);
    CHECK_INT(b->dropped_meetings, 0);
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

static float lowest_of_all_m(const Bodies *b) {
    float lowest_m = b->pos_z[0];
    for (BodyId id = 1; id < b->slot_end; id++) {
        lowest_m = fminf(lowest_m, b->pos_z[id]);
    }
    return lowest_m;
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
    return pyramid_of(yard, friction, (BodyOrder){ { 0, 1, 2 } });
}

/* 0 and 1 are the lower ones, 2 the top; added in the order given */
static float pyramid_of(Yard *yard, float friction, BodyOrder order) {
    const Vec3 at[] = { { 20 - R, 20, R }, { 20 + R, 20, R }, { 20, 20, R + R * sqrtf(3) } };
    yard->base.props = (SurfaceProps){ .friction = 1, .restitution = 0, .rolling_resistance = 0 };
    BodyId ids[3];
    for (int32_t i = 0; i < 3; i++) {
        int32_t which = order.of[i];
        ids[which] = throw_stone(yard, at[which], (Vec3){ 0, 0, 0 });
        /* the lesser of the two counts */
        yard->base.bodies.friction[ids[which]] = which == 2 ? friction : 0.9f;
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
