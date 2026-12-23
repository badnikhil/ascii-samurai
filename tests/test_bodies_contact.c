/* bodies on a plane: bounce, rest, friction, rolling and the grounded flag, each
 * against its textbook value. Ground that bends is in test_bodies_ground.c. */
#include <math.h>
#include <stdio.h>

#include "bodies_fixture.h"

#define PI_F 3.14159265f
#define DEGREES (PI_F / 180)
#define FALL_HEIGHT_M 4.905f
#define BOUNCE_TOLERANCE 0.01
#define MOTION_TOLERANCE 0.005  /* accelerations and speeds on the ground */
#define DISTANCE_TOLERANCE 0.01 /* stopping distances */
#define STILL_M 1e-6f           /* "has not moved" */
#define BALL_RADIUS_M 0.1f
#define BALL_MASS_KG 1.0f
#define BLOCK_RADIUS_M 0.2f
#define BLOCK_HEIGHT_M 0.5f
#define BLOCK_MASS_KG 5.0f
#define WALKER_RADIUS_M 0.22f /* the hero's capsule */
#define WALKER_HEIGHT_M 1.65f
#define WALKER_MASS_KG 55.0f
#define ELASTIC_DRIFT_TOLERANCE 1e-4

static const double G_MPS2 = GRAVITY_MPS2;
static const SurfaceProps ELASTIC_ICE = { .friction = 0,
                                          .restitution = 1,
                                          .rolling_resistance = 0 };
static const SurfaceProps GRIPPY = { .friction = 1, .restitution = 0, .rolling_resistance = 0 };
static const SurfaceProps HALF_GRIP = { .friction = 0.5f,
                                        .restitution = 0,
                                        .rolling_resistance = 0 };
static const SurfaceProps SHORT_GRASS = { .friction = 1,
                                          .restitution = 0,
                                          .rolling_resistance = 0.05f };

static BodySpawn ball_on_incline(float rise_per_m);
static BodySpawn block_on_incline(float rise_per_m);
static float downhill_speed_after(BodiesFixture *f, const BodySpawn *spawn, int32_t steps);
static float apex_after_first_bounce(BodiesFixture *f, int32_t rate_hz);
static bool jump_if_grounded(Bodies *bodies, BodyId id);

TEST_F(BodiesFixture, bounce_height_is_restitution_squared) {
    double ratio = (double)apex_after_first_bounce(fixture, SIM_HZ) / (double)FALL_HEIGHT_M;
    const double restitution = SURFACE_HARD_SOIL.restitution;
    /* a bounce returns restitution^2 of the drop height */
    CHECK_REL(ratio, restitution * restitution, BOUNCE_TOLERANCE);
    printf("  bodies: bounce height ratio %.5f (%.5f)\n", ratio, restitution * restitution);
}

TEST_F(BodiesFixture, an_elastic_bounce_keeps_its_energy) {
    fixture->props = ELASTIC_ICE;
    BodySpawn stone = fixture_stone(1);
    stone.vel_mps = (Vec3){ 0.5f, 0.25f, 0 };
    BodyId id = bodies_add(&fixture->bodies, &stone);
    double start_j = fixture_energy_j(&fixture->bodies, id), worst = 0;
    int32_t bounces = 0;
    for (int32_t i = 0; i < 60 * SIM_HZ; i++) {
        fixture_run(fixture, 1);
        bounces += fixture->bodies.impact_count;
        worst = fmax(worst, fabs(fixture_energy_j(&fixture->bodies, id) - start_j) / start_j);
    }
    /* it keeps bouncing for a minute */
    CHECK(bounces > 60);
    /* with its energy unchanged */
    CHECK(worst < ELASTIC_DRIFT_TOLERANCE);
    printf("  bodies: %d elastic bounces in 60 s, energy drift %.1e\n", bounces, worst);
}

TEST_F(BodiesFixture, bounce_height_does_not_depend_on_the_step_rate) {
    static const int32_t rates_hz[] = { 30, 60, 144, 240 };
    float lowest_m = FALL_HEIGHT_M, highest_m = 0;
    for (int32_t r = 0; r < 4; r++) {
        float apex_m = apex_after_first_bounce(fixture, rates_hz[r]);
        lowest_m = fminf(lowest_m, apex_m);
        highest_m = fmaxf(highest_m, apex_m);
    }
    /* the first bounce is as high at 30 Hz as at 240 Hz */
    CHECK_REL(highest_m, lowest_m, BOUNCE_TOLERANCE);
    printf("  bodies: first bounce apex at 30/60/144/240 Hz: %.5f to %.5f m\n", (double)lowest_m,
           (double)highest_m);
}

TEST_F(BodiesFixture, a_slow_landing_does_not_bounce) {
    fixture->props = ELASTIC_ICE;
    const float drop_m = 0.002f; /* lands at 0.2 m/s, under BODIES_REST_SPEED_MPS */
    BodySpawn stone = fixture_stone(drop_m);
    BodyId id = bodies_add(&fixture->bodies, &stone);
    fixture_run(fixture, SIM_HZ / 4);
    /* even on a perfectly elastic floor a 2 mm drop just lands */
    CHECK(bodies_is_grounded(&fixture->bodies, id));
    CHECK_NEAR(fixture->bodies.vel_z[id], 0, 0);
}

TEST_F(BodiesFixture, a_resting_body_does_not_move) {
    fixture_fill_with_air(fixture);
    BodySpawn stone = fixture_stone(0);
    BodyId id = bodies_add(&fixture->bodies, &stone);
    float fastest_mps = 0, lowest_z = stone.pos.z;
    for (int32_t i = 0; i < 10 * SIM_HZ; i++) {
        fixture_run(fixture, 1);
        fastest_mps = fmaxf(fastest_mps, fixture_speed_mps(&fixture->bodies, id));
        lowest_z = fminf(lowest_z, fixture->bodies.pos_z[id]);
    }
    /* no jitter: its velocity is exactly zero on every step */
    CHECK(fastest_mps == 0);
    /* no sinking and no creep: after 10 s it is where it was put, to the bit */
    CHECK_NEAR(lowest_z, stone.pos.z, 0);
    CHECK_NEAR(fixture->bodies.pos_x[id], stone.pos.x, 0);
    CHECK_NEAR(fixture->bodies.pos_y[id], stone.pos.y, 0);
}

TEST_F(BodiesFixture, a_dropped_body_comes_to_rest_and_stays) {
    fixture_fill_with_air(fixture);
    BodySpawn stone = fixture_stone(0.5f);
    stone.vel_mps = (Vec3){ 1, 0, 0 };
    BodyId id = bodies_add(&fixture->bodies, &stone);
    fixture_run(fixture, 20 * SIM_HZ);
    Vec3 settled = bodies_pos_at(&fixture->bodies, id, 1);
    fixture_run(fixture, 10 * SIM_HZ);
    Vec3 later = bodies_pos_at(&fixture->bodies, id, 1);
    /* once it has stopped it does not move a millimetre in 10 s */
    CHECK_NEAR(later.x, settled.x, STILL_M);
    CHECK_NEAR(later.z, settled.z, STILL_M);
    /* and it lies on the ground, not in it */
    CHECK_NEAR(later.z, STONE_RADIUS_M, STILL_M);
}

TEST_F(BodiesFixture, a_block_holds_below_the_friction_angle) {
    fixture->props = HALF_GRIP; /* atan(0.5) = 26.6 degrees */
    float rise_per_m = -tanf(20 * DEGREES);
    fixture_incline(fixture, rise_per_m);
    BodySpawn block = block_on_incline(rise_per_m);
    BodyId id = bodies_add(&fixture->bodies, &block);
    fixture_run(fixture, 10 * SIM_HZ);
    /* on a 20 degree slope with friction 0.5 a block does not move at all */
    CHECK_NEAR(fixture->bodies.pos_x[id], block.pos.x, 0);
    CHECK_NEAR(fixture->bodies.pos_z[id], block.pos.z, STILL_M);
}

TEST_F(BodiesFixture, a_block_slides_above_the_friction_angle) {
    fixture->props = HALF_GRIP;
    const double slope_rad = 35 * DEGREES, friction = HALF_GRIP.friction;
    float rise_per_m = -tanf(35 * DEGREES);
    fixture_incline(fixture, rise_per_m);
    BodySpawn block = block_on_incline(rise_per_m);
    double speed_mps = (double)downhill_speed_after(fixture, &block, SIM_HZ);
    double expected_mps = G_MPS2 * (sin(slope_rad) - friction * cos(slope_rad));
    /* on a 35 degree slope it slides at g (sin - mu cos) */
    CHECK_REL(speed_mps, expected_mps, MOTION_TOLERANCE);
    printf("  bodies: block on 35 deg, mu 0.5: %.5f m/s after 1 s (%.5f)\n", speed_mps,
           expected_mps);
}

TEST_F(BodiesFixture, a_sphere_rolls_down_at_five_sevenths) {
    fixture->props = GRIPPY;
    const double slope_rad = 10 * DEGREES;
    float rise_per_m = -tanf(10 * DEGREES);
    fixture_incline(fixture, rise_per_m);
    BodySpawn ball = ball_on_incline(rise_per_m);
    double speed_mps = (double)downhill_speed_after(fixture, &ball, SIM_HZ);
    double rim_mps = (double)(fixture_spin_rad_s(&fixture->bodies, 0) * BALL_RADIUS_M);
    double expected_mps = 5.0 / 7.0 * G_MPS2 * sin(slope_rad);
    /* a solid sphere rolls down a 10 degree slope at 5/7 g sin(theta) */
    CHECK_REL(speed_mps, expected_mps, MOTION_TOLERANCE);
    /* without slipping */
    CHECK_REL(rim_mps, speed_mps, MOTION_TOLERANCE);
    printf("  bodies: sphere on 10 deg: %.5f m/s after 1 s (%.5f), rim %.5f\n", speed_mps,
           expected_mps, rim_mps);
}

TEST_F(BodiesFixture, a_sliding_sphere_ends_rolling_at_five_sevenths) {
    fixture->props = HALF_GRIP;
    const float launch_mps = 7;
    const double friction = HALF_GRIP.friction;
    BodySpawn ball = ball_on_incline(0);
    ball.vel_mps = (Vec3){ launch_mps, 0, 0 };
    BodyId id = bodies_add(&fixture->bodies, &ball);
    int32_t steps = 0;
    while (fixture->bodies.vel_x[id] - fixture->bodies.spin_y[id] * BALL_RADIUS_M > 1e-4f &&
           steps < 600) {
        fixture_run(fixture, 1);
        steps++;
    }
    double grip_s = 2 * (double)launch_mps / (7 * friction * G_MPS2);
    /* a sphere thrown sliding ends up rolling at 5/7 of its speed */
    CHECK_REL(fixture->bodies.vel_x[id], 5.0 / 7.0 * (double)launch_mps, MOTION_TOLERANCE);
    /* after 2 v / (7 mu g) seconds */
    CHECK_NEAR(steps, ceil(grip_s * SIM_HZ), 1);
    printf("  bodies: sliding sphere 7 m/s -> rolling %.5f m/s in %d steps (%.2f)\n",
           (double)fixture->bodies.vel_x[id], steps, grip_s * SIM_HZ);
}

TEST_F(BodiesFixture, rolling_resistance_stops_a_ball_in_its_distance) {
    fixture->props = SHORT_GRASS;
    const float launch_mps = 2;
    const double resistance = SHORT_GRASS.rolling_resistance, speed = launch_mps;
    BodySpawn ball = ball_on_incline(0);
    ball.vel_mps = (Vec3){ launch_mps, 0, 0 };
    ball.spin_rad_s = (Vec3){ 0, launch_mps / BALL_RADIUS_M, 0 };
    BodyId id = bodies_add(&fixture->bodies, &ball);
    fixture_run(fixture, 10 * SIM_HZ);
    double rolled_m = (double)(fixture->bodies.pos_x[id] - ball.pos.x);
    double expected_m = speed * speed / (2 * 5.0 / 7.0 * resistance * G_MPS2);
    /* a rolling ball stops after v^2 / (2 * 5/7 * c_rr * g) */
    CHECK_REL(rolled_m, expected_m, DISTANCE_TOLERANCE);
    /* and then it is exactly at rest */
    CHECK_NEAR(fixture_speed_mps(&fixture->bodies, id), 0, 0);
    CHECK_NEAR(fixture_spin_rad_s(&fixture->bodies, id), 0, 0);
    printf("  bodies: ball at 2 m/s, c_rr 0.05, rolls %.4f m (%.4f)\n", rolled_m, expected_m);
}

/* While it slips, friction slows the centre at mu g and spins the ball up at 5/2 (mu - c_rr) g / r:
 * the slip ends after v / (g (mu + 5/2 (mu - c_rr))). */
TEST_F(BodiesFixture, rolling_resistance_also_acts_while_a_ball_slips) {
    const float launch_mps = 7;
    fixture->props =
        (SurfaceProps){ .friction = 0.5f, .restitution = 0, .rolling_resistance = 0.2f };
    BodySpawn ball = ball_on_incline(0);
    ball.vel_mps.x = launch_mps;
    BodyId id = bodies_add(&fixture->bodies, &ball);
    fixture_run(fixture, SIM_HZ / 2);
    const double mu = 0.5, resistance = 0.2, seconds = 0.5; /* the slip lasts 0.57 s */
    CHECK_REL(fixture->bodies.vel_x[id], (double)launch_mps - mu * G_MPS2 * seconds,
              MOTION_TOLERANCE);
    CHECK_REL(fixture->bodies.spin_y[id] * BALL_RADIUS_M,
              2.5 * (mu - resistance) * G_MPS2 * seconds, MOTION_TOLERANCE);
}

/* a top: only the patch of radius c_rr r it stands on resists, with a torque 2/3 mu m g c_rr r */
TEST_F(BodiesFixture, spin_about_the_upright_axis_fades_slowly) {
    fixture->props =
        (SurfaceProps){ .friction = 0.5f, .restitution = 0, .rolling_resistance = 0.05f };
    BodySpawn top = ball_on_incline(0);
    top.spin_rad_s.z = 10;
    BodyId id = bodies_add(&fixture->bodies, &top);
    fixture_run(fixture, SIM_HZ);
    double slowed_rad_s2 = 2.0 / 3 * 0.5 * 0.05 * G_MPS2 * 2.5 / (double)BALL_RADIUS_M;
    CHECK_REL(fixture->bodies.spin_z[id], 10 - slowed_rad_s2, MOTION_TOLERANCE);
    CHECK_NEAR(fixture->bodies.pos_x[id], FIXTURE_X_M, 0);
}

/* the ground alone, mu 0.5, would hold it on 20 degrees */
TEST_F(BodiesFixture, a_slippery_block_slides_where_the_ground_would_hold_it) {
    fixture->props = HALF_GRIP;
    float rise_per_m = -tanf(20 * DEGREES);
    fixture_incline(fixture, rise_per_m);
    BodySpawn block = block_on_incline(rise_per_m);
    block.friction = 0.2f;
    double slope_rad = 20 * (double)DEGREES;
    CHECK_REL(downhill_speed_after(fixture, &block, SIM_HZ),
              G_MPS2 * (sin(slope_rad) - 0.2 * cos(slope_rad)), MOTION_TOLERANCE);
}

/* 0.7 m/s: its rebound at 0.3 would be under BODIES_REST_SPEED_MPS, so it lands without a bounce,
 * and all its energy is in the event */
TEST_F(BodiesFixture, a_landing_without_a_bounce_is_reported_too) {
    const double landing_mps = 0.7;
    BodySpawn stone = fixture_stone((float)(landing_mps * landing_mps / (2 * G_MPS2)));
    bodies_add(&fixture->bodies, &stone);
    int32_t impacts = 0;
    for (int32_t i = 0; i < SIM_HZ; i++) {
        fixture_run(fixture, 1);
        if (fixture->bodies.impact_count > 0) {
            impacts++;
            CHECK_REL(fixture->bodies.impacts[0].normal_speed_mps, landing_mps, 0.01);
            CHECK_REL(fixture->bodies.impacts[0].energy_j,
                      0.5 * (double)STONE_MASS_KG * landing_mps * landing_mps, 0.02);
        }
    }
    CHECK_INT(impacts, 1);
}

TEST_F(BodiesFixture, a_ball_holds_on_a_slope_below_its_rolling_resistance) {
    fixture->props = SHORT_GRASS; /* holds up to a slope of 0.05 */
    const float gentle = -0.03f, steep = -0.08f;
    fixture_incline(fixture, gentle);
    BodySpawn held = ball_on_incline(gentle);
    BodyId id = bodies_add(&fixture->bodies, &held);
    fixture_run(fixture, 10 * SIM_HZ);
    /* a ball stays on a slope of 0.03 when c_rr is 0.05 */
    CHECK(fixture->bodies.pos_x[id] == held.pos.x);
    bodies_remove(&fixture->bodies, id);
    fixture_incline(fixture, steep);
    BodySpawn rolling = ball_on_incline(steep);
    double speed_mps = (double)downhill_speed_after(fixture, &rolling, SIM_HZ);
    const double slope_rad = atan(-(double)steep), resistance = SHORT_GRASS.rolling_resistance;
    double expected_mps = 5.0 / 7.0 * G_MPS2 * (sin(slope_rad) - resistance * cos(slope_rad));
    /* and rolls down a slope of 0.08 at 5/7 g (sin - c_rr cos) */
    CHECK_REL(speed_mps, expected_mps, MOTION_TOLERANCE);
}

/* friction acts at the contact point, so angular momentum about it is kept:
 * I w = (I + m r^2) v / r, v = 2/7 r w for a solid sphere */
TEST_F(BodiesFixture, a_spinning_ball_lands_rolling) {
    fixture->props = HALF_GRIP;
    const float spin_rad_s = 70;
    BodySpawn ball = ball_on_incline(0);
    ball.spin_rad_s = (Vec3){ 0, spin_rad_s, 0 };
    BodyId id = bodies_add(&fixture->bodies, &ball);
    fixture_run(fixture, 2 * SIM_HZ);
    double expected_mps = 2.0 / 7.0 * (double)(spin_rad_s * BALL_RADIUS_M);
    /* a ball set down spinning ends up rolling at 2/7 of its rim speed */
    CHECK_REL(fixture->bodies.vel_x[id], expected_mps, MOTION_TOLERANCE);
    printf("  bodies: ball spinning at 70 rad/s rolls away at %.5f m/s (%.5f)\n",
           (double)fixture->bodies.vel_x[id], expected_mps);
}

TEST_F(BodiesFixture, a_jump_needs_the_ground) {
    BodySpawn walker = block_on_incline(0);
    walker.radius_m = WALKER_RADIUS_M;
    walker.height_m = WALKER_HEIGHT_M;
    walker.mass_kg = WALKER_MASS_KG;
    walker.restitution = 0; /* a person does not bounce */
    walker.pos.z = WALKER_RADIUS_M;
    BodyId id = bodies_add(&fixture->bodies, &walker);
    fixture_run(fixture, 1);
    /* standing: the jump is taken */
    CHECK(jump_if_grounded(&fixture->bodies, id));
    fixture_run(fixture, 1);
    /* one step later the body is in the air */
    CHECK(!bodies_is_grounded(&fixture->bodies, id));
    float rising_mps = fixture->bodies.vel_z[id];
    /* a second jump in the air is refused */
    CHECK(!jump_if_grounded(&fixture->bodies, id));
    CHECK_NEAR(fixture->bodies.vel_z[id], rising_mps, 0);
    int32_t airborne_steps = 1;
    while (!bodies_is_grounded(&fixture->bodies, id) && airborne_steps < 2 * SIM_HZ) {
        fixture_run(fixture, 1);
        airborne_steps++;
    }
    double flight_steps = 2 * (double)JUMP_MPS / G_MPS2 * SIM_HZ;
    /* it is grounded again when it lands, 2 v / g later */
    CHECK_NEAR(airborne_steps, ceil(flight_steps), 1);
    /* and then it can jump again */
    CHECK(jump_if_grounded(&fixture->bodies, id));
}

/* float32 heights are coarser far from zero; rolling must not care */
TEST_F(BodiesFixture, a_sphere_rolls_the_same_high_up) {
    fixture->props = GRIPPY;
    const float altitude_m = 1000;
    float rise_per_m = -tanf(10 * DEGREES);
    fixture_incline(fixture, rise_per_m);
    for (int32_t i = 0; i < FIXTURE_POSTS * FIXTURE_POSTS; i++) {
        fixture->ground.height[i] += altitude_m;
    }
    BodySpawn ball = ball_on_incline(rise_per_m);
    ball.pos.z += altitude_m;
    double speed_mps = (double)downhill_speed_after(fixture, &ball, SIM_HZ);
    double expected_mps = 5.0 / 7.0 * G_MPS2 * sin(10 * (double)DEGREES);
    /* 1000 m up, a sphere still rolls at 5/7 g sin(theta) */
    CHECK_REL(speed_mps, expected_mps, MOTION_TOLERANCE);
    printf("  bodies: sphere on 10 deg at 1000 m altitude: %.5f m/s after 1 s (%.5f)\n", speed_mps,
           expected_mps);
}

/* a ball resting on a plane that rises `rise_per_m` to the east */
static BodySpawn ball_on_incline(float rise_per_m) {
    Vec3 centre = { FIXTURE_X_M, FIXTURE_Y_M, rise_per_m * FIXTURE_X_M + BALL_RADIUS_M };
    return body_spawn_sphere(centre, BALL_RADIUS_M, BALL_MASS_KG);
}

/* an upright capsule, which cannot roll: the stand-in for a block */
static BodySpawn block_on_incline(float rise_per_m) {
    Vec3 centre = { FIXTURE_X_M, FIXTURE_Y_M, rise_per_m * FIXTURE_X_M + BLOCK_RADIUS_M };
    BodySpawn block = body_spawn_sphere(centre, BLOCK_RADIUS_M, BLOCK_MASS_KG);
    block.height_m = BLOCK_HEIGHT_M;
    return block;
}

static float downhill_speed_after(BodiesFixture *f, const BodySpawn *spawn, int32_t steps) {
    BodyId id = bodies_add(&f->bodies, spawn);
    fixture_run(f, steps);
    return fixture_speed_mps(&f->bodies, id);
}

/* drops the stone 4.905 m and returns how high its lowest point comes back up */
static float apex_after_first_bounce(BodiesFixture *f, int32_t rate_hz) {
    BodySpawn stone = fixture_stone(FALL_HEIGHT_M);
    BodyId id = bodies_add(&f->bodies, &stone);
    float apex_z = 0;
    bool bounced = false;
    for (int32_t i = 0; i < 2 * rate_hz; i++) {
        bodies_step(&f->bodies, &(BodySurroundings){ &f->ground, &f->surface, NULL },
                    1.0f / (float)rate_hz);
        bounced = bounced || f->bodies.impact_count > 0;
        apex_z = bounced ? fmaxf(apex_z, f->bodies.pos_z[id]) : 0;
    }
    bodies_remove(&f->bodies, id);
    return apex_z - STONE_RADIUS_M;
}

static bool jump_if_grounded(Bodies *bodies, BodyId id) {
    if (!bodies_is_grounded(bodies, id)) {
        return false;
    }
    bodies_apply_impulse(bodies, id, (Vec3){ 0, 0, bodies->mass_kg[id] * JUMP_MPS });
    return true;
}
