/* bodies on ground that is not a plane: over an edge, down a groove, in a bowl,
 * on rough ground, at a ridge. Planes are in test_bodies_contact.c. */
#include <math.h>
#include <stdio.h>

#include "bodies_fixture.h"
#include "rng.h"

#define PI_F 3.14159265f
#define ENERGY_NOISE_J_PER_KG 1e-3 /* float32 rounding of a step at up to 10 m/s and 10 m up */
#define SUNK_TOLERANCE_M 1e-5f     /* float32 rounding of a height of some metres */
#define SLIDER_RADIUS_M 0.2f
#define SLIDER_MASS_KG 5.0f
#define BOWL_CURVATURE_PER_M 0.005f /* a pendulum 200 m long */
#define MIDDLE_M 64.0f
#define BOWL_PERIOD_TOLERANCE 0.01
#define BOWL_ENERGY_LOSS_TOLERANCE 1e-2 /* each 1 m facet edge is a small inelastic kink */
#define BOWL_ENERGY_GAIN_TOLERANCE 1e-5
#define LIP_X_M 30 /* a level top to here, then a bank or a cliff */
#define BANK_WIDTH_M 3
#define CLIFF_HEIGHT_M 2.0f
#define ROUGHNESS_M 1.5f /* random heights a metre apart: slopes to 56 degrees */
#define PROBES 64        /* directions looked in for the way down */
#define PROBE_M 0.05f

static const double G_MPS2 = GRAVITY_MPS2;
static const SurfaceProps ELASTIC_ICE = { .friction = 0,
                                          .restitution = 1,
                                          .rolling_resistance = 0 };
static const SurfaceProps GRIPPY = { .friction = 1, .restitution = 0, .rolling_resistance = 0 };
static const SurfaceProps TURF = { .friction = 0.65f,
                                   .restitution = 0.3f,
                                   .rolling_resistance = 0.08f };

static BodySpawn slider_at(const Terrain *ground, float x, float y);
static void shape_bowl(Terrain *t);
static void shape_bank(Terrain *t, float slope);
static void shape_groove(Terrain *t, float side_slope, float fall_per_m);
static void shape_rough(Terrain *t, float roughness_m);
static double speed_at_the_foot_of_a_bank(BodiesFixture *f, float slope, float radius_m,
                                          float speed_mps);
static void scatter_on_rough_ground(BodiesFixture *f, float radius_m);
static double largest_gain_j_per_kg(BodiesFixture *f, int32_t steps);
static int32_t asleep_on_too_steep_a_slope(const BodiesFixture *f, float hold_slope);
static float steepest_way_down(const Terrain *t, float x, float y);
static float deepest_after_each_step(BodiesFixture *f, BodySpawn body, int32_t steps);

/* A ball that rolls over the edge at `v` reaches the foot of the bank with
 * v^2 + 10/7 g h less rolling resistance, here none. The slow ones never leave the ground; a
 * faster one flies off the edge and loses a little where it lands. */
TEST_F(BodiesFixture, a_slow_ball_rolls_over_the_edge_of_a_bank) {
    fixture->props = GRIPPY;
    const float radii_m[] = { 0.03f, 0.05f, 0.1f, 0.5f }, slopes[] = { 0.5f, 1, 2 };
    for (int32_t s = 0; s < 3; s++) {
        double fall_m = (double)(slopes[s] * BANK_WIDTH_M);
        for (int32_t r = 0; r < 4; r++) {
            double slow = 0.1, brisk = 0.8;
            CHECK_REL(speed_at_the_foot_of_a_bank(fixture, slopes[s], radii_m[r], (float)slow),
                      sqrt(slow * slow + 10.0 / 7 * G_MPS2 * fall_m), 0.01);
            CHECK_REL(speed_at_the_foot_of_a_bank(fixture, slopes[s], radii_m[r], (float)brisk),
                      sqrt(brisk * brisk + 10.0 / 7 * G_MPS2 * fall_m), 0.02);
        }
    }
}

/* two slopes that face each other hold a body in the crease, which itself falls 0.1 per metre:
 * without friction it slides along it at g sin(a) */
TEST_F(BodiesFixture, a_slider_runs_down_a_groove) {
    fixture->props = ELASTIC_ICE;
    const float side_slopes[] = { 0.5f, 1.5f }, fall_per_m = 0.1f;
    for (int32_t i = 0; i < 2; i++) {
        shape_groove(&fixture->ground, side_slopes[i], fall_per_m);
        BodySpawn slider = slider_at(&fixture->ground, MIDDLE_M, 40);
        BodyId id = bodies_add(&fixture->bodies, &slider);
        fixture_run(fixture, 4 * SIM_HZ);
        CHECK_REL(fixture_speed_mps(&fixture->bodies, id),
                  G_MPS2 * sin(atan((double)fall_per_m)) * 4, 0.01);
        CHECK_NEAR(fixture->bodies.pos_x[id], MIDDLE_M, 0.01);
        bodies_remove(&fixture->bodies, id);
    }
}

/* from the side of a steep groove a ball drops into the crease and then rolls away along it */
TEST_F(BodiesFixture, a_ball_in_a_steep_groove_does_not_get_stuck) {
    fixture->props = TURF;
    fixture->props.restitution = 0;
    shape_groove(&fixture->ground, 1.5f, 0.2f);
    const float radii_m[] = { 0.03f, 0.05f, 0.1f };
    double fall_rad = atan(0.2), resistance = TURF.rolling_resistance;
    for (int32_t r = 0; r < 3; r++) {
        float z = terrain_height(&fixture->ground, MIDDLE_M + 0.3f, 40) + radii_m[r];
        BodySpawn ball =
            body_spawn_sphere((Vec3){ MIDDLE_M + 0.3f, 40, z }, radii_m[r], STONE_MASS_KG);
        BodyId id = bodies_add(&fixture->bodies, &ball);
        fixture_run(fixture, 2 * SIM_HZ);
        float before_mps = fixture_speed_mps(&fixture->bodies, id);
        fixture_run(fixture, 2 * SIM_HZ);
        CHECK_REL(fixture_speed_mps(&fixture->bodies, id) - before_mps,
                  5.0 / 7 * G_MPS2 * (sin(fall_rad) - resistance * cos(fall_rad)) * 2, 0.02);
        bodies_remove(&fixture->bodies, id);
    }
}

/* the largest body is as wide as a terrain cell */
TEST_F(BodiesFixture, bodies_on_rough_ground_never_gain_energy) {
    fixture->props = TURF;
    const float radii_m[] = { 0.03f, 0.1f, 0.5f };
    for (int32_t r = 0; r < 3; r++) {
        shape_rough(&fixture->ground, ROUGHNESS_M);
        scatter_on_rough_ground(fixture, radii_m[r]);
        CHECK(largest_gain_j_per_kg(fixture, 20 * SIM_HZ) < ENERGY_NOISE_J_PER_KG);
    }
}

TEST_F(BodiesFixture, bodies_on_rough_ground_come_to_rest_only_where_they_can_lie) {
    fixture->props = TURF;
    fixture_fill_with_air(fixture);
    const float radii_m[] = { 0.03f, 0.1f, 0.5f };
    for (int32_t r = 0; r < 3; r++) {
        shape_rough(&fixture->ground, ROUGHNESS_M);
        scatter_on_rough_ground(fixture, radii_m[r]);
        fixture_run(fixture, 40 * SIM_HZ);
        CHECK_INT(fixture->bodies.awake_count, 0);
        CHECK_INT(asleep_on_too_steep_a_slope(fixture, TURF.rolling_resistance), 0);
    }
}

TEST_F(BodiesFixture, stones_thrown_at_the_hill_never_gain_energy_and_come_to_rest) {
    fixture->props = TURF;
    fixture_fill_with_air(fixture);
    fixture_hill(fixture);
    Rng rng;
    rng_seed(&rng, 11);
    for (int32_t i = 0; i < 32; i++) {
        Vec3 from = { 54 + 20 * rng_unit(&rng), 54 + 20 * rng_unit(&rng), 4 + 4 * rng_unit(&rng) };
        BodySpawn stone = body_spawn_sphere(from, STONE_RADIUS_M, STONE_MASS_KG);
        stone.vel_mps = (Vec3){ 16 * rng_unit(&rng) - 8, 16 * rng_unit(&rng) - 8, 0 };
        stone.spin_rad_s = (Vec3){ 60 * rng_unit(&rng) - 30, 60 * rng_unit(&rng) - 30, 0 };
        bodies_add(&fixture->bodies, &stone);
    }
    CHECK(largest_gain_j_per_kg(fixture, 30 * SIM_HZ) < ENERGY_NOISE_J_PER_KG);
    CHECK_INT(fixture->bodies.awake_count, 0);
}

/* 30 to 1000 m/s down onto, along and into rough ground: 17 to 555 radii per step */
TEST_F(BodiesFixture, no_body_ends_a_step_under_the_ground) {
    shape_rough(&fixture->ground, ROUGHNESS_M);
    const float speeds_mps[] = { 30, 100, 300, 1000 };
    Rng rng;
    rng_seed(&rng, 3);
    float deepest_m = 0;
    for (int32_t i = 0; i < 400; i++) {
        float speed = speeds_mps[i % 4];
        Vec3 from = { 40 + 48 * rng_unit(&rng), 40 + 48 * rng_unit(&rng), 2 * ROUGHNESS_M };
        BodySpawn body = body_spawn_sphere(from, i % 3 ? STONE_RADIUS_M : 0.3f, STONE_MASS_KG);
        body.vel_mps = (Vec3){ speed * (rng_unit(&rng) - 0.5f), speed * (rng_unit(&rng) - 0.5f),
                               -speed * rng_unit(&rng) };
        deepest_m = fmaxf(deepest_m, deepest_after_each_step(fixture, body, SIM_HZ / 2));
    }
    CHECK(deepest_m < SUNK_TOLERANCE_M);
}

/* elastic and straight down a groove 72 degrees steep: more bounces than one step has room for */
TEST_F(BodiesFixture, a_body_bouncing_in_a_steep_groove_stays_above_it) {
    fixture->props = ELASTIC_ICE;
    shape_groove(&fixture->ground, 3, 0);
    float deepest_m = 0;
    for (int32_t i = 0; i < 20; i++) {
        Vec3 from = { MIDDLE_M + 0.02f * (float)(i + 1), FIXTURE_Y_M, 3 };
        BodySpawn stone = body_spawn_sphere(from, STONE_RADIUS_M, STONE_MASS_KG);
        stone.vel_mps.z = -300;
        deepest_m = fmaxf(deepest_m, deepest_after_each_step(fixture, stone, 30));
    }
    CHECK(deepest_m < SUNK_TOLERANCE_M);
}

/* in the lowest point of lopsided pits, where it has nowhere to go but up */
TEST_F(BodiesFixture, a_buried_body_comes_up_to_the_ground) {
    shape_rough(&fixture->ground, ROUGHNESS_M);
    for (int32_t post = 20; post < 100; post += 4) {
        fixture->ground.height[post * (FIXTURE_POSTS + 1)] = -1;
        BodySpawn stone = body_spawn_sphere((Vec3){ (float)post, (float)post, -2 }, STONE_RADIUS_M,
                                            STONE_MASS_KG);
        CHECK(deepest_after_each_step(fixture, stone, 10) < SUNK_TOLERANCE_M);
    }
}

/* Level at 60 m/s and half a metre up into a slope of 2: it hits where the slope is as high as its
 * lowest point then is. A body this wide moves only two radii a step, so the path is tested every
 * half metre and the rest is up to the search between two tests. */
TEST_F(BodiesFixture, an_impact_is_placed_where_the_path_meets_the_ground) {
    shape_bank(&fixture->ground, -2);
    for (int32_t i = 0; i < 10; i++) {
        BodySpawn ball = body_spawn_sphere((Vec3){ 20 + 0.1f * (float)i, FIXTURE_Y_M, 1 }, 0.5f, 1);
        ball.vel_mps.x = 60;
        BodyId id = bodies_add(&fixture->bodies, &ball);
        for (int32_t step = 0; step < SIM_HZ && fixture->bodies.impact_count == 0; step++) {
            fixture_run(fixture, 1);
        }
        const Vec3 hit = fixture->bodies.impacts[0].pos;
        double flown_s = (double)(hit.x - ball.pos.x) / 60;
        double lowest_point_m = 0.5 - G_MPS2 * flown_s * flown_s / 2;
        CHECK_NEAR(hit.z, lowest_point_m, 1e-3);
        bodies_remove(&fixture->bodies, id);
        fixture_run(fixture, 1); /* clears the impact */
    }
}

/* A ridge 2.5 m high and 4 m wide at its foot, which a 300 m/s stone crosses in less than one step.
 * Shot at it below the top it must be stopped or thrown back, or go over, never through. */
TEST_F(BodiesFixture, a_bullet_does_not_get_through_a_ridge) {
    for (int32_t i = 0; i < FIXTURE_POSTS * FIXTURE_POSTS; i++) {
        float from_top_m = fabsf((float)(i % FIXTURE_POSTS) - MIDDLE_M);
        fixture->ground.height[i] = fmaxf(0, 2.5f * (1 - from_top_m / 2));
    }
    for (int32_t i = 0; i < 20; i++) { /* starts spread over a step's travel */
        BodySpawn bullet = body_spawn_sphere((Vec3){ 40 + 0.25f * (float)i, FIXTURE_Y_M, 1 },
                                             STONE_RADIUS_M, STONE_MASS_KG);
        bullet.vel_mps = (Vec3){ 300, 0, 0 };
        BodyId id = bodies_add(&fixture->bodies, &bullet);
        int32_t impacts = 0;
        for (int32_t step = 0; step < 10; step++) {
            fixture_run(fixture, 1);
            impacts += fixture->bodies.impact_count;
        }
        CHECK(impacts > 0);
        bodies_remove(&fixture->bodies, id);
    }
}

/* Elastic, into a groove 45 degrees steep on both sides, straight down: off one side it flies level
 * into the other and from there straight up again, both within one step. */
TEST_F(BodiesFixture, two_bounces_fit_into_one_step) {
    fixture->props = ELASTIC_ICE;
    shape_groove(&fixture->ground, 1, 0);
    BodySpawn stone =
        body_spawn_sphere((Vec3){ MIDDLE_M + 0.1f, FIXTURE_Y_M, 1 }, STONE_RADIUS_M, STONE_MASS_KG);
    stone.vel_mps.z = -100;
    BodyId id = bodies_add(&fixture->bodies, &stone);
    fixture_run(fixture, 1);
    CHECK_INT(fixture->bodies.impact_count, 2);
    CHECK_REL(fixture->bodies.vel_z[id], 100, 0.01);
    CHECK_NEAR(fixture->bodies.vel_x[id], 0, 1);
    CHECK_NEAR(fixture->bodies.pos_x[id], MIDDLE_M - 0.1f, 0.01);
}

TEST_F(BodiesFixture, a_body_leaves_the_ground_at_an_edge) {
    fixture->props = ELASTIC_ICE;
    shape_bank(&fixture->ground, CLIFF_HEIGHT_M);
    BodySpawn slider = slider_at(&fixture->ground, LIP_X_M - 2, FIXTURE_Y_M);
    slider.vel_mps = (Vec3){ 5, 0, 0 };
    BodyId id = bodies_add(&fixture->bodies, &slider);
    bool grounded_on_top = true, grounded_in_the_air = false;
    for (int32_t i = 0; i < SIM_HZ; i++) {
        fixture_run(fixture, 1);
        float x = fixture->bodies.pos_x[id];
        float gap_m = fixture->bodies.pos_z[id] - SLIDER_RADIUS_M -
                      terrain_height(&fixture->ground, x, FIXTURE_Y_M);
        bool grounded = bodies_is_grounded(&fixture->bodies, id);
        bool past_the_face = x > LIP_X_M + 1 + SLIDER_RADIUS_M;
        grounded_on_top = grounded_on_top && (x > LIP_X_M || grounded);
        grounded_in_the_air = grounded_in_the_air || (past_the_face && gap_m > 0.05f && grounded);
    }
    /* sliding along the top it is grounded */
    CHECK(grounded_on_top);
    /* falling past the cliff, 5 cm or more above the ground, it is not */
    CHECK(!grounded_in_the_air);
    /* and it did go over the edge */
    CHECK(fixture->bodies.pos_x[id] > LIP_X_M + 2);
}

/* a frictionless slider in a parabolic trough z = k x^2 / 2 swings like a
 * pendulum of length 1 / k: period 2 pi / sqrt(g k) for small swings */
TEST_F(BodiesFixture, a_slider_in_a_bowl_keeps_its_period_and_energy) {
    fixture->props = ELASTIC_ICE;
    shape_bowl(&fixture->ground);
    const float start_m = 20; /* twenty 1 m facets up the side, where the slope is 0.1 */
    const double curvature = BOWL_CURVATURE_PER_M;
    BodySpawn slider = slider_at(&fixture->ground, MIDDLE_M + start_m, FIXTURE_Y_M);
    BodyId id = bodies_add(&fixture->bodies, &slider);
    fixture_run(fixture, 1);
    double start_j = fixture_energy_j(&fixture->bodies, id), lowest = 0, highest = 0;
    double swing_j =
        (double)SLIDER_MASS_KG * G_MPS2 * 0.5 * curvature * (double)(start_m * start_m);
    int32_t steps = 1, swings = 0;
    const int32_t wanted_swings = 4;
    while (swings < wanted_swings && steps < 240 * SIM_HZ) {
        float side_before = fixture->bodies.pos_x[id] - MIDDLE_M;
        fixture_run(fixture, 1);
        steps++;
        swings += side_before < 0 && fixture->bodies.pos_x[id] - MIDDLE_M >= 0;
        double drift = (fixture_energy_j(&fixture->bodies, id) - start_j) / swing_j;
        lowest = fmin(lowest, drift);
        highest = fmax(highest, drift);
    }
    double period_s = 2 * (double)PI_F / sqrt(G_MPS2 * curvature);
    double measured_s = (double)steps / SIM_HZ / (wanted_swings - 0.25);
    /* it swings with period 2 pi / sqrt(g k) */
    CHECK_REL(measured_s, period_s, BOWL_PERIOD_TOLERANCE);
    /* it never gains energy */
    CHECK(highest < BOWL_ENERGY_GAIN_TOLERANCE);
    /* and keeps 99 % of it over four swings */
    CHECK(lowest > -BOWL_ENERGY_LOSS_TOLERANCE);
    printf("  bodies: slider in a bowl: period %.3f s (%.3f), energy %+.1e to %+.1e of the swing\n",
           measured_s, period_s, lowest, highest);
}

/* an upright capsule, which cannot roll, resting on the ground at (x, y) */
static BodySpawn slider_at(const Terrain *ground, float x, float y) {
    Vec3 centre = { x, y, terrain_height(ground, x, y) + SLIDER_RADIUS_M };
    BodySpawn slider = body_spawn_sphere(centre, SLIDER_RADIUS_M, SLIDER_MASS_KG);
    slider.height_m = 0.5f;
    return slider;
}

static void shape_bowl(Terrain *t) {
    for (int32_t i = 0; i < FIXTURE_POSTS * FIXTURE_POSTS; i++) {
        float from_centre_m = (float)(i % FIXTURE_POSTS) - MIDDLE_M;
        t->height[i] = 0.5f * BOWL_CURVATURE_PER_M * from_centre_m * from_centre_m;
    }
}

/* level at 0, then down `slope` per metre for BANK_WIDTH_M, then level again */
static void shape_bank(Terrain *t, float slope) {
    for (int32_t i = 0; i < FIXTURE_POSTS * FIXTURE_POSTS; i++) {
        float past_the_lip_m = (float)(i % FIXTURE_POSTS - LIP_X_M);
        t->height[i] = -slope * clampf(past_the_lip_m, 0, BANK_WIDTH_M);
    }
}

/* a V along y with its crease at MIDDLE_M; the crease falls towards the north */
static void shape_groove(Terrain *t, float side_slope, float fall_per_m) {
    for (int32_t i = 0; i < FIXTURE_POSTS * FIXTURE_POSTS; i++) {
        float x = (float)(i % FIXTURE_POSTS), y = (float)(i / FIXTURE_POSTS);
        t->height[i] = side_slope * fabsf(x - MIDDLE_M) - fall_per_m * y;
    }
}

static void shape_rough(Terrain *t, float roughness_m) {
    Rng rng;
    rng_seed(&rng, 7);
    for (int32_t i = 0; i < FIXTURE_POSTS * FIXTURE_POSTS; i++) {
        t->height[i] = roughness_m * rng_unit(&rng);
    }
}

/* 0 when it never gets there */
static double speed_at_the_foot_of_a_bank(BodiesFixture *f, float slope, float radius_m,
                                          float speed_mps) {
    shape_bank(&f->ground, slope);
    BodySpawn ball = body_spawn_sphere((Vec3){ LIP_X_M - 0.01f, FIXTURE_Y_M, radius_m }, radius_m,
                                       STONE_MASS_KG);
    ball.vel_mps.x = speed_mps;
    ball.spin_rad_s.y = speed_mps / radius_m;
    BodyId id = bodies_add(&f->bodies, &ball);
    double fastest_mps = 0;
    for (int32_t i = 0; i < 20 * SIM_HZ && f->bodies.pos_x[id] < LIP_X_M + BANK_WIDTH_M; i++) {
        fastest_mps = (double)fixture_speed_mps(&f->bodies, id);
        fixture_run(f, 1);
    }
    bool arrived = f->bodies.pos_x[id] >= LIP_X_M + BANK_WIDTH_M;
    bodies_remove(&f->bodies, id);
    return arrived ? fastest_mps : 0;
}

/* a pool full of balls dropped from up to 2 m over the bumps, with up to 5 m/s sideways */
static void scatter_on_rough_ground(BodiesFixture *f, float radius_m) {
    while (f->bodies.count > 0) {
        bodies_remove(&f->bodies, f->bodies.count - 1);
    }
    Rng rng;
    rng_seed(&rng, 5);
    for (int32_t i = 0; i < FIXTURE_CAPACITY; i++) {
        Vec3 from = { 10 + 100 * rng_unit(&rng), 10 + 100 * rng_unit(&rng),
                      ROUGHNESS_M + radius_m + 2 * rng_unit(&rng) };
        BodySpawn ball = body_spawn_sphere(from, radius_m, STONE_MASS_KG);
        ball.vel_mps = (Vec3){ 10 * rng_unit(&rng) - 5, 10 * rng_unit(&rng) - 5, 0 };
        bodies_add(&f->bodies, &ball);
    }
}

static double largest_gain_j_per_kg(BodiesFixture *f, int32_t steps) {
    double energy_j[FIXTURE_CAPACITY], largest = -INFINITY;
    for (int32_t step = 0; step <= steps; step++) {
        for (BodyId id = 0; id < f->bodies.slot_end; id++) {
            double now_j = fixture_energy_j(&f->bodies, id);
            double gain = (now_j - energy_j[id]) / (double)f->bodies.mass_kg[id];
            largest = step > 0 ? fmax(largest, gain) : largest;
            energy_j[id] = now_j;
        }
        fixture_run(f, 1);
    }
    return largest;
}

/* half as much again as what holds a ball, so that the ground's own twist does not count */
static int32_t asleep_on_too_steep_a_slope(const BodiesFixture *f, float hold_slope) {
    int32_t too_steep = 0;
    for (BodyId id = 0; id < f->bodies.slot_end; id++) {
        float slope = steepest_way_down(&f->ground, f->bodies.pos_x[id], f->bodies.pos_y[id]);
        too_steep += slope > 1.5f * hold_slope;
    }
    return too_steep;
}

/* in every direction, so also along the crease between two slopes */
static float steepest_way_down(const Terrain *t, float x, float y) {
    float here = terrain_height(t, x, y), steepest = 0;
    for (int32_t i = 0; i < PROBES; i++) {
        float angle = 2 * PI_F * (float)i / PROBES;
        float half_way =
            terrain_height(t, x + 0.5f * PROBE_M * cosf(angle), y + 0.5f * PROBE_M * sinf(angle));
        float there = terrain_height(t, x + PROBE_M * cosf(angle), y + PROBE_M * sinf(angle));
        float slope = fminf(2 * (here - half_way), here - there) / PROBE_M; /* down all the way */
        steepest = fmaxf(steepest, slope);
    }
    return steepest;
}

static float deepest_after_each_step(BodiesFixture *f, BodySpawn body, int32_t steps) {
    BodyId id = bodies_add(&f->bodies, &body);
    float deepest_m = 0;
    for (int32_t i = 0; i < steps; i++) {
        fixture_run(f, 1);
        float ground_z = terrain_height(&f->ground, f->bodies.pos_x[id], f->bodies.pos_y[id]);
        deepest_m = fmaxf(deepest_m, ground_z - (f->bodies.pos_z[id] - body.radius_m));
    }
    bodies_remove(&f->bodies, id);
    return deepest_m;
}
