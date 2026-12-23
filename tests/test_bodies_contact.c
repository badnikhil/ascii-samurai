/* bodies on the ground: bounce, rest, friction, rolling, energy across contact,
 * fast bodies, and the grounded flag, each against its textbook value */
#include <math.h>

#include "bodies_fixture.h"
#include "check.h"
#include "rng.h"

#define PI_F 3.14159265f
#define DEGREES (PI_F / 180)
#define FALL_HEIGHT_M 4.905f
#define BOUNCE_TOLERANCE 0.01   /* the task allows 5 % */
#define MOTION_TOLERANCE 0.005  /* accelerations and speeds on the ground; the task allows 3 % */
#define DISTANCE_TOLERANCE 0.01 /* stopping distances */
#define STILL_M 1e-6f           /* "has not moved": a thousandth of the task's 1 mm */
#define BALL_RADIUS_M 0.1f
#define BALL_MASS_KG 1.0f
#define BLOCK_RADIUS_M 0.2f
#define BLOCK_HEIGHT_M 0.5f
#define BLOCK_MASS_KG 5.0f
#define WALKER_RADIUS_M 0.22f /* the hero's capsule */
#define WALKER_HEIGHT_M 1.65f
#define WALKER_MASS_KG 55.0f
#define JUMP_MPS 4.0f
#define ELASTIC_DRIFT_TOLERANCE 1e-4
#define THROWN_STONES 32
#define ENERGY_NOISE_J 1e-4 /* float32 rounding of one step's energy for a 0.3 kg stone */
#define BULLET_MPS 60.0f    /* 33 radii per step for the stone */
#define SUNK_TOLERANCE_M 1e-3f
#define BOWL_CURVATURE_PER_M 0.005f /* a pendulum 200 m long */
#define BOWL_CENTRE_X_M 64.0f
#define BOWL_PERIOD_TOLERANCE 0.01
#define BOWL_ENERGY_LOSS_TOLERANCE 1e-2 /* each 1 m facet edge is a small inelastic kink */
#define BOWL_ENERGY_GAIN_TOLERANCE 1e-5
#define ROUGHNESS_M 1.5f  /* random heights a metre apart: slopes to 56 degrees */
#define CLIFF_EDGE_X_M 30 /* the top ends here; the face reaches the bottom 1 m further east */
#define CLIFF_HEIGHT_M 2.0f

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
static const SurfaceProps TURF = { .friction = 0.65f,
                                   .restitution = 0.3f,
                                   .rolling_resistance = 0.08f };

static int32_t test_bounce_height_is_restitution_squared(void);
static int32_t test_an_elastic_bounce_keeps_its_energy(void);
static int32_t test_bounce_height_does_not_depend_on_the_step_rate(void);
static int32_t test_a_slow_landing_does_not_bounce(void);
static int32_t test_a_resting_body_does_not_move(void);
static int32_t test_a_dropped_body_comes_to_rest_and_stays(void);
static int32_t test_a_block_holds_below_the_friction_angle(void);
static int32_t test_a_block_slides_above_the_friction_angle(void);
static int32_t test_a_sphere_rolls_down_at_five_sevenths(void);
static int32_t test_a_sliding_sphere_ends_rolling_at_five_sevenths(void);
static int32_t test_rolling_resistance_stops_a_ball_in_its_distance(void);
static int32_t test_a_ball_holds_on_a_slope_below_its_rolling_resistance(void);
static int32_t test_a_spinning_ball_lands_rolling(void);
static int32_t test_energy_never_increases_on_the_ground(void);
static int32_t test_a_fast_body_does_not_go_through_the_ground(void);
static int32_t test_stones_on_rough_ground_come_to_rest(void);
static int32_t test_a_jump_needs_the_ground(void);
static int32_t test_a_body_leaves_the_ground_at_an_edge(void);
static int32_t test_a_slider_in_a_bowl_keeps_its_period_and_energy(void);
static int32_t test_a_sphere_rolls_the_same_high_up(void);
static BodySpawn ball_on_incline(float rise_per_m);
static BodySpawn block_on_incline(float rise_per_m);
static float downhill_speed_after(BodiesFixture *f, const BodySpawn *spawn, int32_t steps);
static float apex_after_first_bounce(BodiesFixture *f, int32_t rate_hz);
static bool jump_if_grounded(Bodies *bodies, BodyId id);
static void shape_bowl(Terrain *t);
static void shape_cliff(Terrain *t);

int32_t test_bodies_contact_run(void) {
    return test_bounce_height_is_restitution_squared() + test_an_elastic_bounce_keeps_its_energy() +
           test_bounce_height_does_not_depend_on_the_step_rate() +
           test_a_slow_landing_does_not_bounce() + test_a_resting_body_does_not_move() +
           test_a_dropped_body_comes_to_rest_and_stays() +
           test_a_block_holds_below_the_friction_angle() +
           test_a_block_slides_above_the_friction_angle() +
           test_a_sphere_rolls_down_at_five_sevenths() +
           test_a_sliding_sphere_ends_rolling_at_five_sevenths() +
           test_rolling_resistance_stops_a_ball_in_its_distance() +
           test_a_ball_holds_on_a_slope_below_its_rolling_resistance() +
           test_a_spinning_ball_lands_rolling() + test_energy_never_increases_on_the_ground() +
           test_a_fast_body_does_not_go_through_the_ground() +
           test_stones_on_rough_ground_come_to_rest() + test_a_jump_needs_the_ground() +
           test_a_body_leaves_the_ground_at_an_edge() +
           test_a_slider_in_a_bowl_keeps_its_period_and_energy() +
           test_a_sphere_rolls_the_same_high_up();
}

static int32_t test_bounce_height_is_restitution_squared(void) {
    int32_t failures = 0;
    BodiesFixture f;
    if (!fixture_open(&f, SURFACE_HARD_SOIL, VACUUM_KGM3)) {
        return 1;
    }
    double ratio = (double)apex_after_first_bounce(&f, FIXTURE_HZ) / (double)FALL_HEIGHT_M;
    const double restitution = SURFACE_HARD_SOIL.restitution;
    CHECK(fixture_within(ratio, restitution * restitution, BOUNCE_TOLERANCE),
          "a bounce returns restitution^2 of the drop height");
    printf("  bodies: bounce height ratio %.5f (%.5f)\n", ratio, restitution * restitution);
    fixture_close(&f);
    return failures;
}

static int32_t test_an_elastic_bounce_keeps_its_energy(void) {
    int32_t failures = 0;
    BodiesFixture f;
    if (!fixture_open(&f, ELASTIC_ICE, VACUUM_KGM3)) {
        return 1;
    }
    BodySpawn stone = fixture_stone(1);
    stone.vel_mps = (Vec3){ 0.5f, 0.25f, 0 };
    BodyId id = bodies_add(&f.bodies, &stone);
    double start_j = fixture_energy_j(&f.bodies, id), worst = 0;
    int32_t bounces = 0;
    for (int32_t i = 0; i < 60 * FIXTURE_HZ; i++) {
        fixture_step(&f);
        bounces += f.bodies.impact_count;
        worst = fmax(worst, fabs(fixture_energy_j(&f.bodies, id) - start_j) / start_j);
    }
    CHECK(bounces > 60, "it keeps bouncing for a minute");
    CHECK(worst < ELASTIC_DRIFT_TOLERANCE, "with its energy unchanged");
    printf("  bodies: %d elastic bounces in 60 s, energy drift %.1e\n", bounces, worst);
    fixture_close(&f);
    return failures;
}

static int32_t test_bounce_height_does_not_depend_on_the_step_rate(void) {
    int32_t failures = 0;
    static const int32_t rates_hz[] = { 30, 60, 144, 240 };
    BodiesFixture f;
    if (!fixture_open(&f, SURFACE_HARD_SOIL, VACUUM_KGM3)) {
        return 1;
    }
    float lowest_m = FALL_HEIGHT_M, highest_m = 0;
    for (int32_t r = 0; r < 4; r++) {
        float apex_m = apex_after_first_bounce(&f, rates_hz[r]);
        lowest_m = fminf(lowest_m, apex_m);
        highest_m = fmaxf(highest_m, apex_m);
    }
    CHECK(fixture_within(highest_m, lowest_m, BOUNCE_TOLERANCE),
          "the first bounce is as high at 30 Hz as at 240 Hz");
    printf("  bodies: first bounce apex at 30/60/144/240 Hz: %.5f to %.5f m\n", (double)lowest_m,
           (double)highest_m);
    fixture_close(&f);
    return failures;
}

static int32_t test_a_slow_landing_does_not_bounce(void) {
    int32_t failures = 0;
    BodiesFixture f;
    if (!fixture_open(&f, ELASTIC_ICE, VACUUM_KGM3)) {
        return 1;
    }
    const float drop_m = 0.002f; /* lands at 0.2 m/s, under BODIES_REST_SPEED_MPS */
    BodySpawn stone = fixture_stone(drop_m);
    BodyId id = bodies_add(&f.bodies, &stone);
    fixture_run(&f, FIXTURE_HZ / 4);
    CHECK(bodies_is_grounded(&f.bodies, id) && f.bodies.vel_z[id] == 0,
          "even on a perfectly elastic floor a 2 mm drop just lands");
    fixture_close(&f);
    return failures;
}

static int32_t test_a_resting_body_does_not_move(void) {
    int32_t failures = 0;
    BodiesFixture f;
    if (!fixture_open(&f, SURFACE_HARD_SOIL, BODIES_AIR_DENSITY_KGM3)) {
        return 1;
    }
    BodySpawn stone = fixture_stone(0);
    BodyId id = bodies_add(&f.bodies, &stone);
    float fastest_mps = 0, lowest_z = stone.pos.z;
    for (int32_t i = 0; i < 10 * FIXTURE_HZ; i++) {
        fixture_step(&f);
        fastest_mps = fmaxf(fastest_mps, fixture_speed_mps(&f.bodies, id));
        lowest_z = fminf(lowest_z, f.bodies.pos_z[id]);
    }
    CHECK(fastest_mps == 0, "no jitter: its velocity is exactly zero on every step");
    CHECK(lowest_z == stone.pos.z && f.bodies.pos_x[id] == stone.pos.x &&
              f.bodies.pos_y[id] == stone.pos.y,
          "no sinking and no creep: after 10 s it is where it was put, to the bit");
    fixture_close(&f);
    return failures;
}

static int32_t test_a_dropped_body_comes_to_rest_and_stays(void) {
    int32_t failures = 0;
    BodiesFixture f;
    if (!fixture_open(&f, SURFACE_HARD_SOIL, BODIES_AIR_DENSITY_KGM3)) {
        return 1;
    }
    BodySpawn stone = fixture_stone(0.5f);
    stone.vel_mps = (Vec3){ 1, 0, 0 };
    BodyId id = bodies_add(&f.bodies, &stone);
    fixture_run(&f, 20 * FIXTURE_HZ);
    Vec3 settled = bodies_pos_at(&f.bodies, id, 1);
    fixture_run(&f, 10 * FIXTURE_HZ);
    Vec3 later = bodies_pos_at(&f.bodies, id, 1);
    CHECK(fabsf(later.x - settled.x) < STILL_M && fabsf(later.z - settled.z) < STILL_M,
          "once it has stopped it does not move a millimetre in 10 s");
    CHECK(fixture_near(later.z, STONE_RADIUS_M, STILL_M), "and it lies on the ground, not in it");
    fixture_close(&f);
    return failures;
}

static int32_t test_a_block_holds_below_the_friction_angle(void) {
    int32_t failures = 0;
    BodiesFixture f;
    if (!fixture_open(&f, HALF_GRIP, VACUUM_KGM3)) { /* atan(0.5) = 26.6 degrees */
        return 1;
    }
    float rise_per_m = -tanf(20 * DEGREES);
    fixture_incline(&f.ground, rise_per_m);
    BodySpawn block = block_on_incline(rise_per_m);
    BodyId id = bodies_add(&f.bodies, &block);
    fixture_run(&f, 10 * FIXTURE_HZ);
    CHECK(f.bodies.pos_x[id] == block.pos.x && fabsf(f.bodies.pos_z[id] - block.pos.z) < STILL_M,
          "on a 20 degree slope with friction 0.5 a block does not move at all");
    fixture_close(&f);
    return failures;
}

static int32_t test_a_block_slides_above_the_friction_angle(void) {
    int32_t failures = 0;
    BodiesFixture f;
    if (!fixture_open(&f, HALF_GRIP, VACUUM_KGM3)) {
        return 1;
    }
    const double slope_rad = 35 * DEGREES, friction = HALF_GRIP.friction;
    float rise_per_m = -tanf(35 * DEGREES);
    fixture_incline(&f.ground, rise_per_m);
    BodySpawn block = block_on_incline(rise_per_m);
    double speed_mps = (double)downhill_speed_after(&f, &block, FIXTURE_HZ);
    double expected_mps = G_MPS2 * (sin(slope_rad) - friction * cos(slope_rad));
    CHECK(fixture_within(speed_mps, expected_mps, MOTION_TOLERANCE),
          "on a 35 degree slope it slides at g (sin - mu cos)");
    printf("  bodies: block on 35 deg, mu 0.5: %.5f m/s after 1 s (%.5f)\n", speed_mps,
           expected_mps);
    fixture_close(&f);
    return failures;
}

static int32_t test_a_sphere_rolls_down_at_five_sevenths(void) {
    int32_t failures = 0;
    BodiesFixture f;
    if (!fixture_open(&f, GRIPPY, VACUUM_KGM3)) {
        return 1;
    }
    const double slope_rad = 10 * DEGREES;
    float rise_per_m = -tanf(10 * DEGREES);
    fixture_incline(&f.ground, rise_per_m);
    BodySpawn ball = ball_on_incline(rise_per_m);
    double speed_mps = (double)downhill_speed_after(&f, &ball, FIXTURE_HZ);
    double rim_mps = (double)(fixture_spin_rad_s(&f.bodies, 0) * BALL_RADIUS_M);
    double expected_mps = 5.0 / 7.0 * G_MPS2 * sin(slope_rad);
    CHECK(fixture_within(speed_mps, expected_mps, MOTION_TOLERANCE),
          "a solid sphere rolls down a 10 degree slope at 5/7 g sin(theta)");
    CHECK(fixture_within(rim_mps, speed_mps, MOTION_TOLERANCE), "without slipping");
    printf("  bodies: sphere on 10 deg: %.5f m/s after 1 s (%.5f), rim %.5f\n", speed_mps,
           expected_mps, rim_mps);
    fixture_close(&f);
    return failures;
}

static int32_t test_a_sliding_sphere_ends_rolling_at_five_sevenths(void) {
    int32_t failures = 0;
    BodiesFixture f;
    if (!fixture_open(&f, HALF_GRIP, VACUUM_KGM3)) {
        return 1;
    }
    const float launch_mps = 7;
    const double friction = HALF_GRIP.friction;
    BodySpawn ball = ball_on_incline(0);
    ball.vel_mps = (Vec3){ launch_mps, 0, 0 };
    BodyId id = bodies_add(&f.bodies, &ball);
    int32_t steps = 0;
    while (f.bodies.vel_x[id] - f.bodies.spin_y[id] * BALL_RADIUS_M > 1e-4f && steps < 600) {
        fixture_step(&f);
        steps++;
    }
    double grip_s = 2 * (double)launch_mps / (7 * friction * G_MPS2);
    CHECK(fixture_within(f.bodies.vel_x[id], 5.0 / 7.0 * (double)launch_mps, MOTION_TOLERANCE),
          "a sphere thrown sliding ends up rolling at 5/7 of its speed");
    CHECK(fixture_near(steps, ceil(grip_s * FIXTURE_HZ), 1), "after 2 v / (7 mu g) seconds");
    printf("  bodies: sliding sphere 7 m/s -> rolling %.5f m/s in %d steps (%.2f)\n",
           (double)f.bodies.vel_x[id], steps, grip_s * FIXTURE_HZ);
    fixture_close(&f);
    return failures;
}

static int32_t test_rolling_resistance_stops_a_ball_in_its_distance(void) {
    int32_t failures = 0;
    BodiesFixture f;
    if (!fixture_open(&f, SHORT_GRASS, VACUUM_KGM3)) {
        return 1;
    }
    const float launch_mps = 2;
    const double resistance = SHORT_GRASS.rolling_resistance, speed = launch_mps;
    BodySpawn ball = ball_on_incline(0);
    ball.vel_mps = (Vec3){ launch_mps, 0, 0 };
    ball.spin_rad_s = (Vec3){ 0, launch_mps / BALL_RADIUS_M, 0 };
    BodyId id = bodies_add(&f.bodies, &ball);
    fixture_run(&f, 10 * FIXTURE_HZ);
    double rolled_m = (double)(f.bodies.pos_x[id] - ball.pos.x);
    double expected_m = speed * speed / (2 * 5.0 / 7.0 * resistance * G_MPS2);
    CHECK(fixture_within(rolled_m, expected_m, DISTANCE_TOLERANCE),
          "a rolling ball stops after v^2 / (2 * 5/7 * c_rr * g)");
    CHECK(fixture_speed_mps(&f.bodies, id) == 0 && fixture_spin_rad_s(&f.bodies, id) == 0,
          "and then it is exactly at rest");
    printf("  bodies: ball at 2 m/s, c_rr 0.05, rolls %.4f m (%.4f)\n", rolled_m, expected_m);
    fixture_close(&f);
    return failures;
}

static int32_t test_a_ball_holds_on_a_slope_below_its_rolling_resistance(void) {
    int32_t failures = 0;
    BodiesFixture f;
    if (!fixture_open(&f, SHORT_GRASS, VACUUM_KGM3)) { /* holds up to a slope of 0.05 */
        return 1;
    }
    const float gentle = -0.03f, steep = -0.08f;
    fixture_incline(&f.ground, gentle);
    BodySpawn held = ball_on_incline(gentle);
    BodyId id = bodies_add(&f.bodies, &held);
    fixture_run(&f, 10 * FIXTURE_HZ);
    CHECK(f.bodies.pos_x[id] == held.pos.x, "a ball stays on a slope of 0.03 when c_rr is 0.05");
    bodies_remove(&f.bodies, id);
    fixture_incline(&f.ground, steep);
    BodySpawn rolling = ball_on_incline(steep);
    double speed_mps = (double)downhill_speed_after(&f, &rolling, FIXTURE_HZ);
    const double slope_rad = atan(-(double)steep), resistance = SHORT_GRASS.rolling_resistance;
    double expected_mps = 5.0 / 7.0 * G_MPS2 * (sin(slope_rad) - resistance * cos(slope_rad));
    CHECK(fixture_within(speed_mps, expected_mps, MOTION_TOLERANCE),
          "and rolls down a slope of 0.08 at 5/7 g (sin - c_rr cos)");
    fixture_close(&f);
    return failures;
}

/* friction acts at the contact point, so angular momentum about it is kept:
 * I w = (I + m r^2) v / r, v = 2/7 r w for a solid sphere */
static int32_t test_a_spinning_ball_lands_rolling(void) {
    int32_t failures = 0;
    BodiesFixture f;
    if (!fixture_open(&f, HALF_GRIP, VACUUM_KGM3)) {
        return 1;
    }
    const float spin_rad_s = 70;
    BodySpawn ball = ball_on_incline(0);
    ball.spin_rad_s = (Vec3){ 0, spin_rad_s, 0 };
    BodyId id = bodies_add(&f.bodies, &ball);
    fixture_run(&f, 2 * FIXTURE_HZ);
    double expected_mps = 2.0 / 7.0 * (double)(spin_rad_s * BALL_RADIUS_M);
    CHECK(fixture_within(f.bodies.vel_x[id], expected_mps, MOTION_TOLERANCE),
          "a ball set down spinning ends up rolling at 2/7 of its rim speed");
    printf("  bodies: ball spinning at 70 rad/s rolls away at %.5f m/s (%.5f)\n",
           (double)f.bodies.vel_x[id], expected_mps);
    fixture_close(&f);
    return failures;
}

static int32_t test_energy_never_increases_on_the_ground(void) {
    int32_t failures = 0;
    BodiesFixture f;
    if (!fixture_open(&f, TURF, BODIES_AIR_DENSITY_KGM3)) {
        return 1;
    }
    World hill;
    world_init(&hill, 1);
    Rng rng;
    rng_seed(&rng, 11);
    double energy_j[THROWN_STONES], worst_gain_j = 0;
    for (BodyId id = 0; id < THROWN_STONES; id++) {
        Vec3 from = { 54 + 20 * rng_unit(&rng), 54 + 20 * rng_unit(&rng), 4 + 4 * rng_unit(&rng) };
        BodySpawn stone = body_spawn_sphere(from, STONE_RADIUS_M, STONE_MASS_KG);
        stone.vel_mps = (Vec3){ 16 * rng_unit(&rng) - 8, 16 * rng_unit(&rng) - 8, 0 };
        stone.spin_rad_s = (Vec3){ 60 * rng_unit(&rng) - 30, 60 * rng_unit(&rng) - 30, 0 };
        energy_j[bodies_add(&f.bodies, &stone)] = 0;
    }
    for (int32_t i = 0; i <= 30 * FIXTURE_HZ; i++) {
        for (BodyId id = 0; id < THROWN_STONES; id++) {
            double now_j = fixture_energy_j(&f.bodies, id);
            worst_gain_j = i > 0 ? fmax(worst_gain_j, now_j - energy_j[id]) : 0;
            energy_j[id] = now_j;
        }
        bodies_step(&f.bodies, &hill.terrain, &f.surface, FIXTURE_DT_S);
    }
    CHECK(worst_gain_j < ENERGY_NOISE_J, "no step of 32 stones thrown at the hill gains energy");
    CHECK(f.bodies.awake_count == 0, "and all of them come to rest and sleep within 30 s");
    printf("  bodies: 32 stones on the hill for 30 s: largest energy gain in a step %.1e J\n",
           worst_gain_j);
    fixture_close(&f);
    return failures;
}

static int32_t test_a_fast_body_does_not_go_through_the_ground(void) {
    int32_t failures = 0;
    BodiesFixture f;
    if (!fixture_open(&f, SURFACE_HARD_SOIL, VACUUM_KGM3)) {
        return 1;
    }
    World hill;
    world_init(&hill, 1);
    const Vec3 aims[] = { { 0, 0, -BULLET_MPS }, { BULLET_MPS, 0, 0 }, { 5 * BULLET_MPS, 0, -9 } };
    float deepest_m = 0;
    for (int32_t a = 0; a < 3; a++) {
        Vec3 from = { 50, 64, 1.5f }; /* west of the hill, which rises to 2.5 m at x = 64 */
        BodySpawn stone = body_spawn_sphere(from, STONE_RADIUS_M, STONE_MASS_KG);
        stone.vel_mps = aims[a];
        BodyId id = bodies_add(&f.bodies, &stone);
        for (int32_t i = 0; i < FIXTURE_HZ; i++) {
            bodies_step(&f.bodies, &hill.terrain, &f.surface, FIXTURE_DT_S);
            float ground_z = terrain_height(&hill.terrain, f.bodies.pos_x[id], f.bodies.pos_y[id]);
            deepest_m = fmaxf(deepest_m, ground_z - (f.bodies.pos_z[id] - STONE_RADIUS_M));
        }
        bodies_remove(&f.bodies, id);
    }
    CHECK(deepest_m < SUNK_TOLERANCE_M,
          "a stone at 60 and at 300 m/s (33 and 167 radii per step) never ends a step underground");
    printf("  bodies: stones at 60 and 300 m/s: deepest below the surface %.1e m\n",
           (double)deepest_m);
    fixture_close(&f);
    return failures;
}

/* in a crease or a pit the ground under the body changes slope with every
 * millimetre, which must not feed it energy */
static int32_t test_stones_on_rough_ground_come_to_rest(void) {
    int32_t failures = 0;
    BodiesFixture f;
    if (!fixture_open(&f, TURF, BODIES_AIR_DENSITY_KGM3)) {
        return 1;
    }
    Rng rng;
    rng_seed(&rng, 7);
    for (int32_t i = 0; i < TERRAIN_W * TERRAIN_H; i++) {
        f.ground.height[i] = ROUGHNESS_M * rng_unit(&rng);
    }
    for (int32_t i = 0; i < FIXTURE_CAPACITY; i++) {
        Vec3 from = { 10 + 100 * rng_unit(&rng), 10 + 100 * rng_unit(&rng), 2 * ROUGHNESS_M };
        BodySpawn stone = body_spawn_sphere(from, STONE_RADIUS_M, STONE_MASS_KG);
        bodies_add(&f.bodies, &stone);
    }
    fixture_run(&f, 30 * FIXTURE_HZ);
    CHECK(f.bodies.awake_count == 0, "64 stones dropped on 1.5 m bumps all sleep within 30 s");
    fixture_close(&f);
    return failures;
}

static int32_t test_a_jump_needs_the_ground(void) {
    int32_t failures = 0;
    BodiesFixture f;
    if (!fixture_open(&f, SURFACE_HARD_SOIL, VACUUM_KGM3)) {
        return 1;
    }
    BodySpawn walker = block_on_incline(0);
    walker.radius_m = WALKER_RADIUS_M;
    walker.height_m = WALKER_HEIGHT_M;
    walker.mass_kg = WALKER_MASS_KG;
    walker.restitution = 0; /* a person does not bounce */
    walker.pos.z = WALKER_RADIUS_M;
    BodyId id = bodies_add(&f.bodies, &walker);
    fixture_step(&f);
    CHECK(jump_if_grounded(&f.bodies, id), "standing: the jump is taken");
    fixture_step(&f);
    CHECK(!bodies_is_grounded(&f.bodies, id), "one step later the body is in the air");
    float rising_mps = f.bodies.vel_z[id];
    CHECK(!jump_if_grounded(&f.bodies, id) && f.bodies.vel_z[id] == rising_mps,
          "a second jump in the air is refused");
    int32_t airborne_steps = 1;
    while (!bodies_is_grounded(&f.bodies, id) && airborne_steps < 2 * FIXTURE_HZ) {
        fixture_step(&f);
        airborne_steps++;
    }
    double flight_steps = 2 * (double)JUMP_MPS / G_MPS2 * FIXTURE_HZ;
    CHECK(fixture_near(airborne_steps, ceil(flight_steps), 1),
          "it is grounded again when it lands, 2 v / g later");
    CHECK(jump_if_grounded(&f.bodies, id), "and then it can jump again");
    fixture_close(&f);
    return failures;
}

static int32_t test_a_body_leaves_the_ground_at_an_edge(void) {
    int32_t failures = 0;
    BodiesFixture f;
    if (!fixture_open(&f, ELASTIC_ICE, VACUUM_KGM3)) {
        return 1;
    }
    shape_cliff(&f.ground);
    BodySpawn slider = block_on_incline(0);
    slider.pos = (Vec3){ CLIFF_EDGE_X_M - 2, FIXTURE_Y_M, CLIFF_HEIGHT_M + BLOCK_RADIUS_M };
    slider.vel_mps = (Vec3){ 5, 0, 0 };
    BodyId id = bodies_add(&f.bodies, &slider);
    bool grounded_on_top = true, grounded_in_the_air = false;
    for (int32_t i = 0; i < FIXTURE_HZ; i++) {
        fixture_step(&f);
        float x = f.bodies.pos_x[id];
        float gap_m =
            f.bodies.pos_z[id] - BLOCK_RADIUS_M - terrain_height(&f.ground, x, FIXTURE_Y_M);
        bool grounded = bodies_is_grounded(&f.bodies, id);
        bool past_the_face = x > CLIFF_EDGE_X_M + 1 + BLOCK_RADIUS_M;
        grounded_on_top = grounded_on_top && (x > CLIFF_EDGE_X_M || grounded);
        grounded_in_the_air = grounded_in_the_air || (past_the_face && gap_m > 0.05f && grounded);
    }
    CHECK(grounded_on_top, "sliding along the top it is grounded");
    CHECK(!grounded_in_the_air, "falling past the cliff, 5 cm or more above the ground, it is not");
    CHECK(f.bodies.pos_x[id] > CLIFF_EDGE_X_M + 2, "and it did go over the edge");
    fixture_close(&f);
    return failures;
}

/* a frictionless slider in a parabolic trough z = k x^2 / 2 swings like a
 * pendulum of length 1 / k: period 2 pi / sqrt(g k) for small swings */
static int32_t test_a_slider_in_a_bowl_keeps_its_period_and_energy(void) {
    int32_t failures = 0;
    BodiesFixture f;
    if (!fixture_open(&f, ELASTIC_ICE, VACUUM_KGM3)) {
        return 1;
    }
    shape_bowl(&f.ground);
    const float start_m = 20; /* twenty 1 m facets up the side, where the slope is 0.1 */
    const double curvature = BOWL_CURVATURE_PER_M;
    BodySpawn slider = block_on_incline(0);
    slider.pos.x = BOWL_CENTRE_X_M + start_m;
    slider.pos.z = terrain_height(&f.ground, slider.pos.x, FIXTURE_Y_M) + BLOCK_RADIUS_M;
    BodyId id = bodies_add(&f.bodies, &slider);
    fixture_step(&f);
    double start_j = fixture_energy_j(&f.bodies, id), lowest = 0, highest = 0;
    double swing_j = (double)BLOCK_MASS_KG * G_MPS2 * 0.5 * curvature * (double)(start_m * start_m);
    int32_t steps = 1, swings = 0;
    const int32_t wanted_swings = 4;
    while (swings < wanted_swings && steps < 240 * FIXTURE_HZ) {
        float side_before = f.bodies.pos_x[id] - BOWL_CENTRE_X_M;
        fixture_step(&f);
        steps++;
        swings += side_before < 0 && f.bodies.pos_x[id] - BOWL_CENTRE_X_M >= 0;
        double drift = (fixture_energy_j(&f.bodies, id) - start_j) / swing_j;
        lowest = fmin(lowest, drift);
        highest = fmax(highest, drift);
    }
    double period_s = 2 * (double)PI_F / sqrt(G_MPS2 * curvature);
    double measured_s = (double)steps / FIXTURE_HZ / (wanted_swings - 0.25);
    CHECK(fixture_within(measured_s, period_s, BOWL_PERIOD_TOLERANCE),
          "it swings with period 2 pi / sqrt(g k)");
    CHECK(highest < BOWL_ENERGY_GAIN_TOLERANCE, "it never gains energy");
    CHECK(lowest > -BOWL_ENERGY_LOSS_TOLERANCE, "and keeps 99 % of it over four swings");
    printf("  bodies: slider in a bowl: period %.3f s (%.3f), energy %+.1e to %+.1e of the swing\n",
           measured_s, period_s, lowest, highest);
    fixture_close(&f);
    return failures;
}

/* float32 heights are coarser far from zero; rolling must not care */
static int32_t test_a_sphere_rolls_the_same_high_up(void) {
    int32_t failures = 0;
    BodiesFixture f;
    if (!fixture_open(&f, GRIPPY, VACUUM_KGM3)) {
        return 1;
    }
    const float altitude_m = 1000;
    float rise_per_m = -tanf(10 * DEGREES);
    fixture_incline(&f.ground, rise_per_m);
    for (int32_t i = 0; i < TERRAIN_W * TERRAIN_H; i++) {
        f.ground.height[i] += altitude_m;
    }
    BodySpawn ball = ball_on_incline(rise_per_m);
    ball.pos.z += altitude_m;
    double speed_mps = (double)downhill_speed_after(&f, &ball, FIXTURE_HZ);
    double expected_mps = 5.0 / 7.0 * G_MPS2 * sin(10 * (double)DEGREES);
    CHECK(fixture_within(speed_mps, expected_mps, MOTION_TOLERANCE),
          "1000 m up, a sphere still rolls at 5/7 g sin(theta)");
    printf("  bodies: sphere on 10 deg at 1000 m altitude: %.5f m/s after 1 s (%.5f)\n", speed_mps,
           expected_mps);
    fixture_close(&f);
    return failures;
}

/* a ball resting on a plane that rises `rise_per_m` to the east */
static BodySpawn ball_on_incline(float rise_per_m) {
    float up = 1 / sqrtf(1 + rise_per_m * rise_per_m);
    Vec3 centre = { FIXTURE_X_M, FIXTURE_Y_M, rise_per_m * FIXTURE_X_M + BALL_RADIUS_M / up };
    return body_spawn_sphere(centre, BALL_RADIUS_M, BALL_MASS_KG);
}

/* an upright capsule, which cannot roll: the stand-in for a block */
static BodySpawn block_on_incline(float rise_per_m) {
    float up = 1 / sqrtf(1 + rise_per_m * rise_per_m);
    Vec3 centre = { FIXTURE_X_M, FIXTURE_Y_M, rise_per_m * FIXTURE_X_M + BLOCK_RADIUS_M / up };
    BodySpawn block = body_spawn_sphere(centre, BLOCK_RADIUS_M, BLOCK_MASS_KG);
    block.height_m = BLOCK_HEIGHT_M;
    block.kind = BODY_KIND_BLOCK;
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
        bodies_step(&f->bodies, &f->ground, &f->surface, 1.0f / (float)rate_hz);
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

static void shape_bowl(Terrain *t) {
    for (int32_t i = 0; i < TERRAIN_W * TERRAIN_H; i++) {
        float from_centre_m = (float)(i % TERRAIN_W) - BOWL_CENTRE_X_M;
        t->height[i] = 0.5f * BOWL_CURVATURE_PER_M * from_centre_m * from_centre_m;
    }
}

static void shape_cliff(Terrain *t) {
    for (int32_t i = 0; i < TERRAIN_W * TERRAIN_H; i++) {
        t->height[i] = i % TERRAIN_W <= CLIFF_EDGE_X_M ? CLIFF_HEIGHT_M : 0;
    }
}
