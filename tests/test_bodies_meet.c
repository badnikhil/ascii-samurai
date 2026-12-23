/* bodies against colliders and against each other: collisions with their textbook values, things
 * at rest on and against others, and what must never happen (energy from nothing, a stone inside
 * or through something) */
#include <math.h>
#include <stdio.h>

#include "bodies_fixture.h"
#include "bodies_meetings.h"
#include "rng.h"

#define DEGREES (PI_F / 180)
#define R 0.05f /* the stones of these tests */
#define MASS_KG 1.4f
#define HIGH_M 50.0f /* collisions up here never meet the ground */
#define POOL 256
#define RAIN 100
#define OVERLAP_LIMIT_M 2.5e-3f /* a twentieth of a radius */
#define HEAP_PEN_M 0.6f         /* half its width */

static const SurfaceProps FRICTIONLESS = { .friction = 0,
                                           .restitution = 1,
                                           .rolling_resistance = 0 };
static const SurfaceProps WOOD = { .friction = 0.4f,
                                   .restitution = 0.5f,
                                   .rolling_resistance = 0.02f };

typedef struct {
    BodiesFixture base; /* its pool is one whose bodies meet */
    Colliders colliders;
} Yard;

static bool yard_setup(Yard *fixture);
static void yard_teardown(Yard *fixture);
static void run(Yard *yard, int32_t steps);
static BodyId throw_stone(Yard *yard, Vec3 from, Vec3 vel_mps);
static BodyId add_elastic(Yard *yard, Vec3 from, Vec3 vel_mps);
static ColliderId stand(Yard *yard, Shape shape, const SurfaceProps *surface);
static Vec3 velocity(const Bodies *b, BodyId id);
static Vec3 position(const Bodies *b, BodyId id);
static float gap_between(const Bodies *b, BodyId one, BodyId other);
static double energy_of_all_j(const Bodies *b);
static float deepest_overlap_m(const Yard *yard);
static float pyramid_top_after_5_s(Yard *yard, float friction);
static void rain_into_a_pen(Yard *yard, uint32_t seed);

FIXTURE(Yard, yard_setup, yard_teardown)

/* the pool of the other test files */
TEST_F(BodiesFixture, bodies_of_a_pool_that_do_not_meet_pass_through_each_other) {
    BodySpawn one = fixture_stone(HIGH_M), other = one;
    one.vel_mps.x = 10;
    other.pos.x += 1;
    BodyId id = bodies_add(&fixture->bodies, &one);
    bodies_add(&fixture->bodies, &other);
    fixture_run(fixture, SIM_HZ / 2);
    CHECK_NEAR(velocity(&fixture->bodies, id).x, 10, 0);
}

TEST_F(Yard, equal_masses_head_on_swap_their_speeds) {
    BodyId a = add_elastic(fixture, (Vec3){ 20, 20, HIGH_M }, (Vec3){ 10, 0, 0 });
    BodyId b = add_elastic(fixture, (Vec3){ 21, 20, HIGH_M }, (Vec3){ -6, 0, 0 });
    run(fixture, 12);
    const Bodies *bodies = &fixture->base.bodies;
    CHECK_REL(velocity(bodies, a).x, -6, 1e-4);
    CHECK_REL(velocity(bodies, b).x, 10, 1e-4);
    /* they meet after (1 - 2 R) / 16 s, and each goes on from there with the other's speed */
    float met_s = (1 - 2 * R) / 16, after_s = 12 * SIM_DT_S - met_s;
    CHECK_NEAR(position(bodies, a).x, 20 + 10 * met_s - 6 * after_s, 1e-3);
    CHECK_NEAR(position(bodies, b).x, 21 - 6 * met_s + 10 * after_s, 1e-3);
}

/* v1 = (m1 u1 + m2 u2 + m2 e (u2 - u1)) / (m1 + m2), and the other way round */
TEST_F(Yard, unequal_masses_part_with_restitution_times_their_approach) {
    BodySpawn light = body_spawn_sphere((Vec3){ 20, 20, HIGH_M }, R, 1);
    BodySpawn heavy = body_spawn_sphere((Vec3){ 21, 20, HIGH_M }, 0.08f, 3);
    light.vel_mps.x = 10;
    heavy.vel_mps.x = -6;
    light.restitution = 0.5f;
    BodyId a = bodies_add(&fixture->base.bodies, &light);
    BodyId b = bodies_add(&fixture->base.bodies, &heavy);
    run(fixture, 12);
    CHECK_NEAR(velocity(&fixture->base.bodies, a).x, (10 - 18 + 3 * 0.5f * -16) / 4, 1e-4);
    CHECK_NEAR(velocity(&fixture->base.bodies, b).x, (10 - 18 + 1 * 0.5f * 16) / 4, 1e-4);
}

/* the struck one leaves along the line of centres, the other at right angles to it */
TEST_F(Yard, a_glancing_elastic_blow_sends_equal_masses_apart_at_90_degrees) {
    BodyId a = add_elastic(fixture, (Vec3){ 20, 20, HIGH_M }, (Vec3){ 10, 0, 0 });
    BodyId b = add_elastic(fixture, (Vec3){ 21, 20 + R, HIGH_M }, (Vec3){ 0, 0, 0 });
    run(fixture, 12);
    Vec3 va = velocity(&fixture->base.bodies, a), vb = velocity(&fixture->base.bodies, b);
    float between = acosf((va.x * vb.x + va.y * vb.y) / (hypotf(va.x, va.y) * hypotf(vb.x, vb.y)));
    CHECK_NEAR(between / DEGREES, 90, 0.01);
    /* centres 2 R apart, R off the line: 30 degrees */
    CHECK_NEAR(atan2f(vb.y, vb.x) / DEGREES, 30, 0.2);
}

/* with friction and spin, unequal in every way, in a vacuum: gravity acts on both alike */
TEST_F(Yard, every_collision_keeps_the_momentum_and_adds_no_energy) {
    Rng rng;
    rng_seed(&rng, 21);
    Bodies *b = &fixture->base.bodies;
    int32_t hits = 0;
    double worst_momentum = 0, most_gained = 0;
    for (int32_t i = 0; i < 300; i++) {
        Vec3 at = { 20, 20, HIGH_M };
        BodySpawn one = body_spawn_sphere(at, 0.02f + 0.1f * rng_unit(&rng), 0.1f + rng_unit(&rng));
        at.x += 1;
        at.y += 0.1f * rng_unit(&rng);
        at.z += 0.1f * rng_unit(&rng);
        BodySpawn two = body_spawn_sphere(at, 0.02f + 0.1f * rng_unit(&rng), 0.1f + rng_unit(&rng));
        one.vel_mps = (Vec3){ 20 * rng_unit(&rng), 0, 0 };
        two.vel_mps = (Vec3){ -20 * rng_unit(&rng) - 1, 0, 0 };
        one.spin_rad_s = (Vec3){ 40 * rng_unit(&rng) - 20, 9, 40 * rng_unit(&rng) - 20 };
        one.friction = rng_unit(&rng);
        one.restitution = rng_unit(&rng);
        BodyId a = bodies_add(b, &one), c = bodies_add(b, &two);
        Vec3 before =
            vec3_add(vec3_scale(one.vel_mps, one.mass_kg), vec3_scale(two.vel_mps, two.mass_kg));
        double energy = energy_of_all_j(b);
        run(fixture, 60);
        Vec3 after = vec3_add(vec3_scale(velocity(b, a), one.mass_kg),
                              vec3_scale(velocity(b, c), two.mass_kg));
        after.z += GRAVITY_MPS2 * (one.mass_kg + two.mass_kg);
        double size = (double)(one.mass_kg * one.vel_mps.x - two.mass_kg * two.vel_mps.x);
        worst_momentum = fmax(worst_momentum, (double)vec3_len(vec3_sub(after, before)) / size);
        most_gained = fmax(most_gained, energy_of_all_j(b) / energy - 1);
        hits += fabsf(velocity(b, a).x - one.vel_mps.x) > 1e-3f;
        bodies_remove(b, a);
        bodies_remove(b, c);
    }
    CHECK(hits > 150);
    CHECK_NEAR(worst_momentum, 0, 1e-4);
    CHECK_NEAR(most_gained, 0, 1e-6);
    printf("  bodies: %d collisions, momentum %.1e off, energy gained %.1e\n", hits, worst_momentum,
           most_gained);
}

/* five in a row, touching, struck by a sixth: the last one leaves with all the speed */
TEST_F(Yard, a_blow_runs_through_a_row_of_touching_balls) {
    BodyId first = add_elastic(fixture, (Vec3){ 20, 20, HIGH_M }, (Vec3){ 0, 0, 0 });
    for (int32_t i = 1; i < 5; i++) {
        add_elastic(fixture, (Vec3){ 20 + 2 * R * (float)i, 20, HIGH_M }, (Vec3){ 0, 0, 0 });
    }
    BodyId striker = add_elastic(fixture, (Vec3){ 19, 20, HIGH_M }, (Vec3){ 5, 0, 0 });
    run(fixture, 20);
    for (BodyId id = first; id < first + 4; id++) {
        CHECK_NEAR(velocity(&fixture->base.bodies, id).x, 0, 1e-3);
    }
    CHECK_NEAR(velocity(&fixture->base.bodies, first + 4).x, 5, 1e-3);
    CHECK_NEAR(velocity(&fixture->base.bodies, striker).x, 0, 1e-3);
}

/* a round post, no friction, no loss: the angle to the surface is the same after as before. The
 * stone passes 0.1 off the middle of a post of 0.15, so the normal is asin(0.1 / 0.2) = 30 degrees
 * off its way and it leaves at 180 - 2 * 30. */
TEST_F(Yard, a_stone_leaves_a_post_at_the_mirrored_angle) {
    stand(fixture, shape_post((Vec3){ 22, 20, 0 }, 0.15f, 100), &FRICTIONLESS);
    BodyId id = add_elastic(fixture, (Vec3){ 20, 20.1f, HIGH_M }, (Vec3){ 10, 0, 0 });
    run(fixture, 20);
    Vec3 v = velocity(&fixture->base.bodies, id);
    CHECK_NEAR(atan2f(v.y, v.x) / DEGREES, 120, 0.1);
    CHECK_NEAR(hypotf(v.x, v.y), 10, 1e-3);
    CHECK_NEAR(v.z, -GRAVITY_MPS2 * 20 * SIM_DT_S, 1e-3); /* the post is upright */
}

/* Against a wall at 45 degrees, 10 m/s: the way in is 7.07, e of it comes back. A ball that grips
 * ends rolling along the wall at 5/7 of its speed; one that slips loses mu (1 + e) 7.07. */
TEST_F(Yard, a_bounce_off_a_wall_follows_restitution_and_friction) {
    const float each_way_mps = 10 / sqrtf(2);
    const struct {
        SurfaceProps wall;
        float along_mps, spin_rad_s;
    } cases[] = {
        { { 1.0f, 0.5f, 0 }, each_way_mps * 5 / 7, each_way_mps * 5 / 7 / R },
        { { 0.1f, 0.5f, 0 },
          each_way_mps * (1 - 0.1f * 1.5f),
          2.5f * 0.1f * 1.5f * each_way_mps / R },
    };
    for (int32_t i = 0; i < 2; i++) {
        float x = 20 + 10 * (float)i;
        stand(fixture, shape_wall((Vec3){ x, 22, 0 }, (Vec2){ 4, 0.1f }, 100), &cases[i].wall);
        BodyId id = throw_stone(fixture, (Vec3){ x, 21.7f, HIGH_M },
                                (Vec3){ each_way_mps, each_way_mps, 0 });
        fixture->base.bodies.restitution[id] = fixture->base.bodies.friction[id] = 1;
        run(fixture, 4); /* before gravity turns the slip downwards */
        Vec3 v = velocity(&fixture->base.bodies, id);
        CHECK_REL(v.y, -0.5f * each_way_mps, 1e-3);
        CHECK_REL(v.x, cases[i].along_mps, 5e-3);
        CHECK_REL(fixture->base.bodies.spin_z[id], cases[i].spin_rad_s, 1e-2);
    }
}

/* a bamboo stem of 5 cm and a stone of 3 cm that lies still, at 5 to 400 m/s: 7 m a step */
TEST_F(Yard, nothing_fast_passes_through_a_thin_post_or_a_stone) {
    stand(fixture, shape_post((Vec3){ 40, 20, 0 }, 0.025f, 100), &WOOD);
    Bodies *b = &fixture->base.bodies;
    int32_t through_post = 0, through_stone = 0, tries = 0;
    for (float speed_mps = 5; speed_mps < 400; speed_mps *= 1.13f) {
        int32_t steps = (int32_t)ceilf(12 / (speed_mps * SIM_DT_S));
        BodyId at_post =
            throw_stone(fixture, (Vec3){ 30, 20.02f, HIGH_M }, (Vec3){ speed_mps, 0, 0 });
        BodyId target = throw_stone(fixture, (Vec3){ 40, 40, HIGH_M }, (Vec3){ 0, 0, 0 });
        BodyId at_stone =
            throw_stone(fixture, (Vec3){ 30, 40.02f, HIGH_M }, (Vec3){ speed_mps, 0, 0 });
        run(fixture, steps < 170 ? steps : 170);
        through_post += velocity(b, at_post).x > 0.99f * speed_mps;
        through_stone += velocity(b, target).x < 0.1f * speed_mps;
        bodies_remove(b, at_post);
        bodies_remove(b, target);
        bodies_remove(b, at_stone);
        tries++;
    }
    CHECK(tries > 30);
    CHECK_INT(through_post, 0);
    CHECK_INT(through_stone, 0);
}

/* thrown down at 45 degrees, it bounces off the ground and then has to meet the next within the
 * same step */
TEST_F(Yard, a_stone_that_bounces_in_a_step_still_meets_what_comes_after) {
    fixture->base.props = FRICTIONLESS;
    BodyId target = throw_stone(fixture, (Vec3){ 20.3f, 20, R + 0.12f }, (Vec3){ 0, 0, 0 });
    BodyId thrown = add_elastic(fixture, (Vec3){ 20, 20, R + 0.17f }, (Vec3){ 60, 0, -60 });
    run(fixture, 1);
    CHECK(velocity(&fixture->base.bodies, target).x > 10);
    CHECK(velocity(&fixture->base.bodies, thrown).x < 50);
}

/* a metre behind the post is not at the post, however it looks from the side */
TEST_F(Yard, a_stone_that_passes_behind_a_post_flies_on) {
    stand(fixture, shape_post((Vec3){ 22, 20, 0 }, 0.15f, 100), &WOOD);
    BodyId id = throw_stone(fixture, (Vec3){ 20, 21, HIGH_M }, (Vec3){ 10, 0, 0 });
    run(fixture, 30);
    CHECK_NEAR(velocity(&fixture->base.bodies, id).x, 10, 0);
    CHECK_NEAR(position(&fixture->base.bodies, id).x, 25, 1e-4);
}

TEST_F(Yard, a_stone_dropped_on_a_block_comes_to_rest_on_it_and_sleeps) {
    stand(fixture, shape_wall((Vec3){ 20, 20, 0 }, (Vec2){ 0.5f, 0.5f }, 1), &WOOD);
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
    stand(fixture, shape_post((Vec3){ 25, 20, -10 }, 0.15f, 20), &WOOD);
    BodyId id = throw_stone(fixture, (Vec3){ 22, 20, -4.4f + R }, (Vec3){ 0, 0, 0 });
    run(fixture, 15 * SIM_HZ);
    const Bodies *b = &fixture->base.bodies;
    CHECK(b->flags[id] & BODY_ASLEEP);
    CHECK_NEAR(position(b, id).x, 25 - 0.15f - R, 5e-4);
    CHECK_NEAR(position(b, id).y, 20, 1e-3);
}

/* 10 s against a wall, pushed with twice its weight */
TEST_F(Yard, a_stone_pushed_against_a_wall_stays_out_of_it) {
    stand(fixture, shape_wall((Vec3){ 21, 20, 0 }, (Vec2){ 0.1f, 2 }, 2), &WOOD);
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
    ColliderId block = stand(fixture, shape_wall((Vec3){ 20, 20, 0 }, (Vec2){ 1, 1 }, 1), &WOOD);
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

/* Something carried at 3 m/s, an upright capsule: a stone at rest is knocked away at (1 + e) 3,
 * one thrown at its chest comes back, and nothing slows it down. */
TEST_F(Yard, a_carried_capsule_knocks_stones_away_and_is_not_moved) {
    Bodies *b = &fixture->base.bodies;
    BodySpawn walker = body_spawn_sphere((Vec3){ 20, 20, 0.3f }, 0.3f, 55);
    walker.height_m = 1.7f;
    walker.restitution = 0.5f;
    walker.kinematic = true;
    BodyId id = bodies_add(b, &walker);
    BodyId waist = throw_stone(fixture, (Vec3){ 20.5f, 20, 1 }, (Vec3){ 0, 0, 3 });
    BodyId above = throw_stone(fixture, (Vec3){ 20.5f, 20, 1.9f }, (Vec3){ 0, 0, 3 });
    for (int32_t i = 0; i < 12; i++) {
        float x = 20 + 3 * SIM_DT_S * (float)i;
        bodies_carry(b, id, (Vec3){ x, 20, 0.3f }, (Vec3){ x + 3 * SIM_DT_S, 20, 0.3f }, SIM_DT_S);
        run(fixture, 1);
    }
    CHECK_NEAR(velocity(b, waist).x, 4.5, 1e-3);
    CHECK_NEAR(velocity(b, above).x, 0, 0);
    CHECK_NEAR(position(b, id).x, 20.6, 1e-4);
}

/* in the order of the slots, sleepers too, a removed one not */
TEST_F(Yard, proxies_tell_where_every_body_is_and_how_big) {
    Bodies *b = &fixture->base.bodies;
    BodySpawn walker = body_spawn_sphere((Vec3){ 20, 21, 5.3f }, 0.3f, 55);
    walker.height_m = 1.7f;
    walker.vel_mps = (Vec3){ 1, 2, 3 };
    BodyId gone = throw_stone(fixture, (Vec3){ 5, 5, 5 }, (Vec3){ 0, 0, 0 });
    bodies_add(b, &walker);
    throw_stone(fixture, (Vec3){ 9, 8, 7 }, (Vec3){ 0, 0, 0 });
    bodies_remove(b, gone);
    BodyProxy all[4];
    CHECK_INT(bodies_proxies(b, all, 4), 2);
    CHECK_NEAR(all[0].foot.y, 21, 0);
    CHECK_NEAR(all[0].foot.z, 5, 1e-6);
    CHECK_NEAR(all[0].vel_mps.y, 2, 0);
    CHECK_NEAR(all[0].height_m, 1.7, 1e-6);
    CHECK_NEAR(all[0].mass_kg, 55, 0);
    CHECK_NEAR(all[1].foot.z, 7 - R, 1e-6);
    CHECK_NEAR(all[1].height_m, 2 * R, 1e-6);
    CHECK_INT(bodies_proxies(b, all, 1), 1);
}

/* company far away costs a body nothing: its way is the same to the last bit */
TEST_F(Yard, a_body_with_nothing_near_moves_exactly_as_alone) {
    fixture_hill(&fixture->base);
    stand(fixture, shape_post((Vec3){ 100, 100, 0 }, 0.15f, 3), &WOOD);
    throw_stone(fixture, (Vec3){ 100, 20, R }, (Vec3){ 0, 0, 0 });
    BodyId id = throw_stone(fixture, (Vec3){ 50, 60, 3 }, (Vec3){ 6, 1, 4 });
    Bodies alone = { 0 };
    REQUIRE(bodies_init(&alone, &(BodiesConfig){ .capacity = 1 }));
    BodySpawn same = body_spawn_sphere((Vec3){ 50, 60, 3 }, R, MASS_KG);
    same.vel_mps = (Vec3){ 6, 1, 4 };
    same.restitution = 0.8f;
    same.friction = 0.65f;
    bodies_add(&alone, &same);
    BodySurroundings around = { &fixture->base.ground, &fixture->base.surface, NULL };
    int32_t different = 0;
    for (int32_t i = 0; i < 5 * SIM_HZ; i++) {
        run(fixture, 1);
        bodies_step(&alone, &around, SIM_DT_S);
        Vec3 one = position(&fixture->base.bodies, id), other = position(&alone, 0);
        different += one.x != other.x || one.y != other.y || one.z != other.z;
    }
    bodies_shutdown(&alone);
    CHECK_INT(different, 0);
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
}

static bool yard_setup(Yard *fixture) {
    bool has_base = fixture_setup(&fixture->base);
    bodies_shutdown(&fixture->base.bodies);
    return has_base && colliders_init(&fixture->colliders, 16) &&
           bodies_init(&fixture->base.bodies, &(BodiesConfig){ .capacity = POOL, .meet = true });
}

static void yard_teardown(Yard *fixture) {
    colliders_shutdown(&fixture->colliders);
    fixture_teardown(&fixture->base);
}

static void run(Yard *yard, int32_t steps) {
    BodySurroundings around = { &yard->base.ground, &yard->base.surface, &yard->colliders };
    for (int32_t i = 0; i < steps; i++) {
        bodies_step(&yard->base.bodies, &around, SIM_DT_S);
    }
}

/* granite against granite */
static BodyId throw_stone(Yard *yard, Vec3 from, Vec3 vel_mps) {
    BodySpawn stone = body_spawn_sphere(from, R, MASS_KG);
    stone.vel_mps = vel_mps;
    stone.restitution = 0.8f;
    stone.friction = 0.65f;
    return bodies_add(&yard->base.bodies, &stone);
}

static BodyId add_elastic(Yard *yard, Vec3 from, Vec3 vel_mps) {
    BodySpawn ball = body_spawn_sphere(from, R, 1);
    ball.vel_mps = vel_mps;
    ball.restitution = 1;
    ball.friction = 0;
    return bodies_add(&yard->base.bodies, &ball);
}

static ColliderId stand(Yard *yard, Shape shape, const SurfaceProps *surface) {
    ColliderId id = colliders_add(&yard->colliders, &shape, surface);
    CHECK(id != COLLIDER_NONE);
    return id;
}

static Vec3 velocity(const Bodies *b, BodyId id) {
    return (Vec3){ b->vel_x[id], b->vel_y[id], b->vel_z[id] };
}

static Vec3 position(const Bodies *b, BodyId id) {
    return bodies_pos_at(b, id, 1);
}

static float gap_between(const Bodies *b, BodyId one, BodyId other) {
    return vec3_len(vec3_sub(position(b, one), position(b, other))) - b->radius_m[one] -
           b->radius_m[other];
}

static double energy_of_all_j(const Bodies *b) {
    double sum = 0;
    for (BodyId id = 0; id < b->slot_end; id++) {
        sum += b->flags[id] & BODY_ALIVE ? fixture_energy_j(b, id) : 0;
    }
    return sum;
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
    stand(yard, shape_wall((Vec3){ 20, 20 - out, -1 }, (Vec2){ wide, thin }, 5), &WOOD);
    stand(yard, shape_wall((Vec3){ 20, 20 + out, -1 }, (Vec2){ wide, thin }, 5), &WOOD);
    stand(yard, shape_wall((Vec3){ 20 - out, 20, -1 }, (Vec2){ thin, wide }, 5), &WOOD);
    stand(yard, shape_wall((Vec3){ 20 + out, 20, -1 }, (Vec2){ thin, wide }, 5), &WOOD);
    Rng rng;
    rng_seed(&rng, seed);
    for (int32_t i = 0; i < RAIN; i++) {
        float x = 19.6f + 0.2f * (float)(i % 5) + 0.02f * rng_unit(&rng);
        float y = 19.6f + 0.2f * (float)(i / 5 % 5) + 0.02f * rng_unit(&rng);
        throw_stone(yard, (Vec3){ x, y, 0.3f + 0.15f * (float)(i / 25) }, (Vec3){ 0, 0, 0 });
    }
}
