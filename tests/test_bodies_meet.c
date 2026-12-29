/* bodies in flight against colliders and against each other: collisions with their textbook values,
 * and nothing gets through anything */
#include <math.h>
#include <stdio.h>

#include "bodies_yard.h"
#include "rng.h"

#define DEGREES (PI_F / 180)
#define HIGH_M 50.0f /* collisions up here never meet the ground */

static const SurfaceProps FRICTIONLESS = { .friction = 0,
                                           .restitution = 1,
                                           .rolling_resistance = 0 };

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

/* Head-on at 5 m/s with 3 m/s across, e 0.5, mu 0.1 against 0.9: the lesser holds, so the blow of
 * (1 + e) u / 2 per kilogram drags 0.1 of itself across: 0.375 m/s, taken from one and given to the
 * other, and it turns both the same way, by 2.5 / R of that. */
TEST_F(Yard, a_blow_across_drags_and_turns_both_by_the_lesser_friction) {
    BodySpawn one = body_spawn_sphere((Vec3){ 20, 20, HIGH_M }, R, 1), other = one;
    one.vel_mps = (Vec3){ 5, 3, 0 };
    one.friction = 0.9f;
    one.restitution = 0.5f;
    other.pos.x += 2 * R + 0.02f;
    other.pos.y += 0.012f; /* where the first has got to by then */
    other.friction = 0.1f;
    BodyId a = bodies_add(&fixture->base.bodies, &one);
    BodyId b = bodies_add(&fixture->base.bodies, &other);
    run(fixture, 1);
    const Bodies *bodies = &fixture->base.bodies;
    CHECK_NEAR(velocity(bodies, a).y, 3 - 0.375, 0.01);
    CHECK_NEAR(velocity(bodies, b).y, 0.375, 0.01);
    CHECK_REL(bodies->spin_z[a], -2.5f * 0.375f / R, 0.02);
    CHECK_REL(bodies->spin_z[b], -2.5f * 0.375f / R, 0.02);
}

/* The one below lies on the ground, so it cannot give way: the falling one comes back with all of
 * e, not with the part it would get from a free one. */
TEST_F(Yard, a_stone_dropped_on_a_stone_that_lies_there_bounces_as_off_the_ground) {
    BodyId low = add_elastic(fixture, (Vec3){ 20, 20, R }, (Vec3){ 0, 0, 0 });
    BodyId top = add_elastic(fixture, (Vec3){ 20, 20, 3 * R + 0.05f }, (Vec3){ 0, 0, -4 });
    fixture->base.bodies.restitution[top] = 0.8f;
    run(fixture, 1);
    float hits_at_s = 0.0123f; /* 0.05 m at 4 m/s and falling */
    float hit_mps = 4 + GRAVITY_MPS2 * hits_at_s;
    CHECK_NEAR(velocity(&fixture->base.bodies, top).z,
               0.8f * hit_mps - GRAVITY_MPS2 * (SIM_DT_S - hits_at_s), 0.01);
    CHECK_NEAR(position(&fixture->base.bodies, low).z, R, 0);
}

/* A pebble of 0.4 kg under a ball of 5.5 kg that comes down at 2.5 m/s. It is hammered between the
 * ball and the ground many times in a step; the ball must not get into it. */
TEST_F(Yard, a_pebble_between_a_ball_and_the_ground_keeps_the_ball_out) {
    BodySpawn pebble = body_spawn_sphere((Vec3){ 20.014f, 20.015f, 0.0436f }, 0.033f, 0.42f);
    BodySpawn ball = body_spawn_sphere((Vec3){ 20, 20, 0.1634f }, 0.079f, 5.49f);
    pebble.vel_mps.z = 0.52f;
    ball.vel_mps.z = -2.45f;
    pebble.restitution = ball.restitution = 0.8f;
    pebble.friction = ball.friction = 0.65f;
    BodyId a = bodies_add(&fixture->base.bodies, &pebble);
    BodyId b = bodies_add(&fixture->base.bodies, &ball);
    float deepest_m = 0;
    for (int32_t i = 0; i < 30; i++) {
        run(fixture, 1);
        deepest_m = fmaxf(deepest_m, -gap_between(&fixture->base.bodies, a, b));
    }
    CHECK(deepest_m < 0.1f * 0.033f);
}

/* It lies on a thin post and is knocked off it at 20 m/s: from then on nothing holds it up. */
TEST_F(Yard, a_stone_knocked_off_its_support_falls_at_once) {
    stand(fixture, shape_post((Vec3){ 20, 20, 0 }, 0.01f, 5), &FRICTIONLESS);
    BodyId id = add_elastic(fixture, (Vec3){ 20, 20, 5 + R }, (Vec3){ 0, 0, 0 });
    run(fixture, 3);
    add_elastic(fixture, (Vec3){ 20 - 2 * R - 1e-3f, 20, 5 + R }, (Vec3){ 20, 0, 0 });
    run(fixture, 1);
    CHECK_REL(velocity(&fixture->base.bodies, id).x, 20, 1e-3);
    CHECK_NEAR(velocity(&fixture->base.bodies, id).z, -GRAVITY_MPS2 * SIM_DT_S, 0.01);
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

/* The same within one step: the first two lie against each other, which is known before the third
 * strikes, and that must not keep the first from striking the second. */
TEST_F(Yard, a_struck_ball_strikes_what_it_lay_against_in_the_same_step) {
    BodyId last = add_elastic(fixture, (Vec3){ 20 + 2 * R, 20, HIGH_M }, (Vec3){ 0, 0, 0 });
    BodyId first = add_elastic(fixture, (Vec3){ 20, 20, HIGH_M }, (Vec3){ 0, 0, 0 });
    add_elastic(fixture, (Vec3){ 20 - 2 * R - 0.02f, 20, HIGH_M }, (Vec3){ 5, 0, 0 });
    run(fixture, 1);
    CHECK_NEAR(velocity(&fixture->base.bodies, first).x, 0, 1e-3);
    CHECK_NEAR(velocity(&fixture->base.bodies, last).x, 5, 1e-3);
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
        { { 1.0f, 0.5f, 0, 0, false }, each_way_mps * 5 / 7, each_way_mps * 5 / 7 / R },
        { { 0.1f, 0.5f, 0, 0, false },
          each_way_mps * (1 - 0.1f * 1.5f),
          2.5f * 0.1f * 1.5f * each_way_mps / R },
        /* with rolling resistance c, 5/7 of c (1 + e) 7.07 less */
        { { 1.0f, 0.5f, 0.05f, 0, false },
          each_way_mps * 5 / 7 * (1 - 0.05f * 1.5f),
          each_way_mps * 5 / 7 * (1 - 0.05f * 1.5f) / R },
    };
    for (int32_t i = 0; i < 3; i++) {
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
    stand(fixture, shape_post((Vec3){ 40, 20, 0 }, 0.025f, 100), &SURFACE_WOOD);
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

/* Side by side in speed, so nothing but the bounce of the first brings them together: off the
 * ground, and off a wall. Neither may come out on the other side of the other. */
TEST_F(Yard, the_second_of_two_does_not_pass_the_first_when_that_bounces_back) {
    const Bodies *b = &fixture->base.bodies;
    stand(fixture, shape_wall((Vec3){ 30, 40, 0 }, (Vec2){ 0.1f, 2 }, 100), &SURFACE_WOOD);
    int32_t passed = 0;
    for (int32_t i = 0; i < 20; i++) {
        float ahead_m = 0.12f + 0.02f * (float)i, start_m = 0.05f * (float)i;
        BodyId low = add_elastic(fixture, (Vec3){ 20, 20, 1 + start_m }, (Vec3){ 0, 0, -30 });
        BodyId high =
            add_elastic(fixture, (Vec3){ 20, 20, 1 + start_m + ahead_m }, (Vec3){ 0, 0, -30 });
        BodyId first = add_elastic(fixture, (Vec3){ 29 - start_m, 40, HIGH_M }, (Vec3){ 30, 0, 0 });
        BodyId second =
            add_elastic(fixture, (Vec3){ 29 - start_m - ahead_m, 40, HIGH_M }, (Vec3){ 30, 0, 0 });
        run(fixture, 12);
        passed += position(b, high).z < position(b, low).z;
        passed += position(b, second).x > position(b, first).x;
        const BodyId all[] = { low, high, first, second };
        for (int32_t k = 0; k < 4; k++) {
            bodies_remove(&fixture->base.bodies, all[k]);
        }
    }
    CHECK_INT(passed, 0);
}

/* From x = 38.2 at 60 m/s, a metre a step, off a wall 0.2 m ahead and back past where it started,
 * within one step: what stands there, across the edge of a search cell at 38, is struck. */
TEST_F(Yard, a_stone_that_bounces_back_past_its_start_meets_what_is_there) {
    stand(fixture, shape_wall((Vec3){ 38.55f, 20, 0 }, (Vec2){ 0.1f, 2 }, 100), &FRICTIONLESS);
    BodyId behind = add_elastic(fixture, (Vec3){ 37.9f, 20, HIGH_M }, (Vec3){ 0, 0, 0 });
    add_elastic(fixture, (Vec3){ 38.2f, 20, HIGH_M }, (Vec3){ 60, 0, 0 });
    run(fixture, 1);
    CHECK_REL(velocity(&fixture->base.bodies, behind).x, -60, 1e-3);
}

/* the struck stone lay still; now it has half a metre to go in the same step, to a stem and to a
 * third stone in the next cell */
TEST_F(Yard, a_struck_stone_meets_what_its_new_path_crosses) {
    const Bodies *b = &fixture->base.bodies;
    stand(fixture, shape_post((Vec3){ 20.6f, 20, 0 }, 0.025f, 100), &FRICTIONLESS);
    BodyId at_stem = add_elastic(fixture, (Vec3){ 20.2f, 20, HIGH_M }, (Vec3){ 0, 0, 0 });
    add_elastic(fixture, (Vec3){ 20, 20, HIGH_M }, (Vec3){ 60, 0, 0 });
    BodyId struck = add_elastic(fixture, (Vec3){ 29.8f, 40, HIGH_M }, (Vec3){ 0, 0, 0 });
    BodyId third = add_elastic(fixture, (Vec3){ 30.2f, 40, HIGH_M }, (Vec3){ 0, 0, 0 });
    add_elastic(fixture, (Vec3){ 29.6f, 40, HIGH_M }, (Vec3){ 60, 0, 0 });
    run(fixture, 1);
    CHECK(position(b, at_stem).x < 20.6f);
    CHECK_NEAR(velocity(b, struck).x, 0, 1e-3);
    CHECK_REL(velocity(b, third).x, 60, 1e-3);
}

/* a block a metre tall thrown under a beam at 0.8 m: its head is stopped */
TEST_F(Yard, a_tall_body_hits_what_only_its_head_reaches) {
    stand(fixture, shape_wall((Vec3){ 22, 20, HIGH_M + 0.7f }, (Vec2){ 0.1f, 2 }, 1),
          &SURFACE_WOOD);
    BodySpawn block = body_spawn_sphere((Vec3){ 20, 20, HIGH_M + 0.1f }, 0.1f, 5);
    block.height_m = 1;
    block.vel_mps.x = 20;
    BodyId id = bodies_add(&fixture->base.bodies, &block);
    run(fixture, 10);
    CHECK_NEAR(velocity(&fixture->base.bodies, id).x, -10, 1e-3);
}

/* looking ahead for a meeting walks the step an extra time, but a landing is reported once */
TEST_F(Yard, a_landing_beside_another_stone_is_one_impact) {
    throw_stone(fixture, (Vec3){ 20.15f, 20, R }, (Vec3){ 0, 0, 0 });
    throw_stone(fixture, (Vec3){ 20, 20, 0.1f }, (Vec3){ 0, 0, -10 });
    run(fixture, 1);
    CHECK_INT(fixture->base.bodies.impact_count, 1);
}

/* a metre behind the post is not at the post, however it looks from the side */
TEST_F(Yard, a_stone_that_passes_behind_a_post_flies_on) {
    stand(fixture, shape_post((Vec3){ 22, 20, 0 }, 0.15f, 100), &SURFACE_WOOD);
    BodyId id = throw_stone(fixture, (Vec3){ 20, 21, HIGH_M }, (Vec3){ 10, 0, 0 });
    run(fixture, 30);
    CHECK_NEAR(velocity(&fixture->base.bodies, id).x, 10, 0);
    CHECK_NEAR(position(&fixture->base.bodies, id).x, 25, 1e-4);
}

/* Something carried at 3 m/s, an upright capsule of 55 kg: a stone of 1.4 kg in its way leaves at
 * (1 + e) 3 M / (M + m), one over its head is left alone. Of its own speed it keeps
 * (M - e m) / (M + m); then its owner carries it on. */
TEST_F(Yard, a_carried_capsule_knocks_stones_away_and_feels_it) {
    Bodies *b = &fixture->base.bodies;
    BodySpawn walker = body_spawn_sphere((Vec3){ 20, 20, 0.3f }, 0.3f, 55);
    walker.height_m = 1.7f;
    walker.restitution = 0.5f;
    walker.kinematic = true;
    BodyId id = bodies_add(b, &walker);
    BodyId waist = throw_stone(fixture, (Vec3){ 20.5f, 20, 1 }, (Vec3){ 0, 0, 3 });
    BodyId above = throw_stone(fixture, (Vec3){ 20.5f, 20, 1.9f }, (Vec3){ 0, 0, 3 });
    float slowest_mps = 3;
    for (int32_t i = 0; i < 12; i++) {
        float x = 20 + 3 * SIM_DT_S * (float)i;
        bodies_carry(b, id, (Vec3){ x, 20, 0.3f }, (Vec3){ x + 3 * SIM_DT_S, 20, 0.3f }, SIM_DT_S);
        run(fixture, 1);
        slowest_mps = fminf(slowest_mps, velocity(b, id).x);
    }
    CHECK_NEAR(velocity(b, waist).x, 4.5f * 55 / (55 + MASS_KG), 1e-3);
    CHECK_NEAR(slowest_mps, 3 * (55 - 0.5f * MASS_KG) / (55 + MASS_KG), 1e-3);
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
    CHECK_INT(bodies_proxies(b, all, 4, BODY_NONE), 2);
    CHECK_NEAR(all[0].foot.y, 21, 0);
    CHECK_NEAR(all[0].foot.z, 5, 1e-6);
    CHECK_NEAR(all[0].vel_mps.y, 2, 0);
    CHECK_NEAR(all[0].height_m, 1.7, 1e-6);
    CHECK_NEAR(all[0].mass_kg, 55, 0);
    CHECK_NEAR(all[1].foot.z, 7 - R, 1e-6);
    CHECK_NEAR(all[1].height_m, 2 * R, 1e-6);
    CHECK_INT(bodies_proxies(b, all, 1, BODY_NONE), 1);
}

/* company far away costs a body nothing: its way is the same to the last bit */
TEST_F(Yard, a_body_with_nothing_near_moves_exactly_as_alone) {
    fixture_hill(&fixture->base);
    stand(fixture, shape_post((Vec3){ 100, 100, 0 }, 0.15f, 3), &SURFACE_WOOD);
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
