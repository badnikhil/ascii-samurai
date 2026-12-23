/* bodies in the air: free fall, projectiles, drag, momentum, energy, spin, and
 * independence of the step rate, each against its textbook value */
#include <math.h>
#include <stdio.h>

#include "bodies_fixture.h"

#define PI_F 3.14159265f
#define FALL_HEIGHT_M 4.905f    /* one second of free fall: g / 2 */
#define FALL_TOLERANCE 1e-4     /* the integrator is exact: this is float32 rounding */
#define TEXTBOOK_TOLERANCE 1e-3 /* 0.1 % */
#define LAUNCH_SPEED_MPS 10.0f
#define LAUNCH_ANGLE_RAD (PI_F / 4)
#define HIGH_UP_M 9000.0f      /* room to fall for a minute without landing */
#define ROOM_FOR_10_S_M 400.0f /* enough for the 10 s flights; float32 is finer down here */
#define TERMINAL_TOLERANCE 1e-3
#define FEATHER_DRAG_AREA_M2 49.0f      /* with 0.3 kg in air: drag 100 per metre */
#define FEATHER_TERMINAL_TOLERANCE 0.05 /* gravity * dt is half its terminal speed: see the doc */
#define ENERGY_DRIFT_TOLERANCE 1e-4     /* float32 velocity again: 3.6e-5 measured over 600 steps */
#define MOMENTUM_TOLERANCE 1e-4         /* float32 velocity: up to half an ulp of error per step */
#define RATE_TOLERANCE_M 5e-4f

static const double G_MPS2 = GRAVITY_MPS2;
static const int32_t STEP_RATES_HZ[] = { 30, 60, 120, 144, 240 };
#define STEP_RATE_COUNT (int32_t)(sizeof STEP_RATES_HZ / sizeof STEP_RATES_HZ[0])

static double stone_terminal_speed_mps(void);

TEST_F(BodiesFixture, free_fall_covers_half_g_t_squared) {
    BodySpawn stone = fixture_stone(2 * FALL_HEIGHT_M);
    BodyId id = bodies_add(&fixture->bodies, &stone);
    fixture_run(fixture, SIM_HZ);
    double fallen_m = (double)(stone.pos.z - fixture->bodies.pos_z[id]);
    /* 1 s of free fall is 4.905 m */
    CHECK_REL(fallen_m, FALL_HEIGHT_M, FALL_TOLERANCE);
    /* and ends at 9.81 m/s */
    CHECK_REL(-fixture->bodies.vel_z[id], GRAVITY_MPS2, FALL_TOLERANCE);
    printf("  bodies: free fall 1 s = %.6f m (4.905000), %.5f m/s\n", fallen_m,
           (double)-fixture->bodies.vel_z[id]);
}

TEST_F(BodiesFixture, a_fall_of_4_905_m_takes_one_second) {
    BodySpawn stone = fixture_stone(FALL_HEIGHT_M);
    bodies_add(&fixture->bodies, &stone);
    int32_t steps = 0;
    while (fixture->bodies.impact_count == 0 && steps < 2 * SIM_HZ) {
        fixture_run(fixture, 1);
        steps++;
    }
    /* lands after 1.000 s +/- one step */
    CHECK_NEAR(steps, SIM_HZ, 1);
    /* and hits at 9.81 m/s */
    CHECK_INT(fixture->bodies.impact_count, 1);
    CHECK_REL(fixture->bodies.impacts[0].normal_speed_mps, GRAVITY_MPS2, TEXTBOOK_TOLERANCE);
    printf("  bodies: 4.905 m fall lands in step %d of %d\n", steps, SIM_HZ);
}

TEST_F(BodiesFixture, projectile_lands_at_its_range) {
    BodySpawn stone = fixture_stone(0);
    stone.vel_mps = (Vec3){ LAUNCH_SPEED_MPS * cosf(LAUNCH_ANGLE_RAD), 0,
                            LAUNCH_SPEED_MPS * sinf(LAUNCH_ANGLE_RAD) };
    bodies_add(&fixture->bodies, &stone);
    int32_t steps = 0;
    while (fixture->bodies.impact_count == 0 && steps < 4 * SIM_HZ) {
        fixture_run(fixture, 1);
        steps++;
    }
    const double speed_mps = LAUNCH_SPEED_MPS, angle_rad = LAUNCH_ANGLE_RAD;
    double range_m = speed_mps * speed_mps * sin(2 * angle_rad) / G_MPS2;
    double time_s = 2 * speed_mps * sin(angle_rad) / G_MPS2;
    double landed_m = (double)(fixture->bodies.impacts[0].pos.x - stone.pos.x);
    /* range is v^2 sin(2 theta) / g */
    CHECK_INT(fixture->bodies.impact_count, 1);
    CHECK_REL(landed_m, range_m, TEXTBOOK_TOLERANCE);
    /* flight time is 2 v sin(theta) / g */
    CHECK_NEAR(steps, ceil(time_s * SIM_HZ), 1);
    printf("  bodies: projectile range %.5f m (%.5f), landed in step %d (%.2f)\n", landed_m,
           range_m, steps, time_s * SIM_HZ);
}

TEST_F(BodiesFixture, projectile_peaks_at_its_apex) {
    BodySpawn stone = fixture_stone(0);
    float rise_mps = LAUNCH_SPEED_MPS * sinf(LAUNCH_ANGLE_RAD);
    stone.vel_mps = (Vec3){ LAUNCH_SPEED_MPS * cosf(LAUNCH_ANGLE_RAD), 0, rise_mps };
    BodyId id = bodies_add(&fixture->bodies, &stone);
    float top_z = stone.pos.z;
    for (int32_t i = 0; i < SIM_HZ; i++) {
        fixture_run(fixture, 1);
        top_z = fmaxf(top_z, fixture->bodies.pos_z[id]);
    }
    const double rise = rise_mps;
    /* apex is (v sin theta)^2 / 2g */
    CHECK_REL(top_z - stone.pos.z, rise * rise / (2 * G_MPS2), TEXTBOOK_TOLERANCE);
}

TEST_F(BodiesFixture, stone_reaches_its_terminal_speed) {
    fixture_fill_with_air(fixture);
    BodySpawn stone = fixture_stone(HIGH_UP_M);
    BodyId id = bodies_add(&fixture->bodies, &stone);
    fixture_run(fixture, 60 * SIM_HZ);
    double terminal_mps = stone_terminal_speed_mps();
    /* terminal speed is sqrt(2 m g / (rho Cd A)), 60 m/s for the stone */
    CHECK_REL(-fixture->bodies.vel_z[id], terminal_mps, TERMINAL_TOLERANCE);
    printf("  bodies: stone terminal speed %.4f m/s (%.4f)\n", (double)-fixture->bodies.vel_z[id],
           terminal_mps);
}

TEST_F(BodiesFixture, falling_with_drag_follows_the_tanh_law) {
    fixture_fill_with_air(fixture);
    BodySpawn stone = fixture_stone(ROOM_FOR_10_S_M);
    BodyId id = bodies_add(&fixture->bodies, &stone);
    const double fall_s = 3;
    fixture_run(fixture, (int32_t)fall_s * SIM_HZ);
    double terminal_mps = stone_terminal_speed_mps();
    double pace = G_MPS2 * fall_s / terminal_mps;
    double speed_mps = terminal_mps * tanh(pace);
    double fallen_m = terminal_mps * terminal_mps / G_MPS2 * log(cosh(pace));
    /* speed is vt tanh(g t / vt) */
    CHECK_REL(-fixture->bodies.vel_z[id], speed_mps, TEXTBOOK_TOLERANCE);
    /* distance is vt^2 / g ln cosh(g t / vt) */
    CHECK_REL(stone.pos.z - fixture->bodies.pos_z[id], fallen_m, TEXTBOOK_TOLERANCE);
}

/* explicit drag reverses the velocity when drag * speed * dt > 2; here it is 166 */
TEST_F(BodiesFixture, drag_is_stable_far_past_the_explicit_limit) {
    fixture_fill_with_air(fixture);
    BodySpawn feather = fixture_stone(HIGH_UP_M);
    feather.drag_area_m2 = FEATHER_DRAG_AREA_M2;
    feather.vel_mps = (Vec3){ 100, 0, 0 };
    BodyId id = bodies_add(&fixture->bodies, &feather);
    bool never_reversed = true, never_sped_up = true;
    float speed_mps = fixture_speed_mps(&fixture->bodies, id);
    for (int32_t i = 0; i < 2 * SIM_HZ; i++) {
        fixture_run(fixture, 1);
        never_reversed = never_reversed && fixture->bodies.vel_x[id] >= 0;
        never_sped_up = never_sped_up && fixture->bodies.vel_x[id] <= speed_mps;
        speed_mps = fixture->bodies.vel_x[id];
    }
    const double drag_per_m = fixture->bodies.drag_per_m[id];
    double terminal_mps = sqrt(G_MPS2 / drag_per_m);
    /* strong drag only ever slows the body */
    CHECK(never_reversed);
    CHECK(never_sped_up);
    /* and it still settles at its terminal speed */
    CHECK_REL(-fixture->bodies.vel_z[id], terminal_mps, FEATHER_TERMINAL_TOLERANCE);
    printf("  bodies: drag * speed * dt = %.0f at launch: terminal %.4f m/s (%.4f)\n",
           drag_per_m * 100 * (double)SIM_DT_S, (double)-fixture->bodies.vel_z[id], terminal_mps);
}

TEST_F(BodiesFixture, momentum_changes_by_weight_times_time) {
    BodySpawn stone = fixture_stone(ROOM_FOR_10_S_M);
    stone.vel_mps = (Vec3){ 7, -3, 12 };
    BodyId id = bodies_add(&fixture->bodies, &stone);
    const int32_t seconds = 10;
    fixture_run(fixture, seconds * SIM_HZ);
    const double mass_kg = STONE_MASS_KG, gained_mps = fixture->bodies.vel_z[id] - stone.vel_mps.z;
    double impulse_ns = mass_kg * gained_mps, weight_times_time = -mass_kg * G_MPS2 * seconds;
    /* horizontal momentum is conserved to the bit */
    CHECK_NEAR(fixture->bodies.vel_x[id], stone.vel_mps.x, 0);
    CHECK_NEAR(fixture->bodies.vel_y[id], stone.vel_mps.y, 0);
    /* vertical momentum changes by m g t */
    CHECK_REL(impulse_ns, weight_times_time, MOMENTUM_TOLERANCE);
    printf("  bodies: momentum after 10 s of flight %.6f N s (%.6f)\n", impulse_ns,
           weight_times_time);
}

TEST_F(BodiesFixture, energy_is_conserved_in_a_vacuum) {
    BodySpawn stone = fixture_stone(ROOM_FOR_10_S_M);
    stone.vel_mps = (Vec3){ 7, -3, 12 };
    BodyId id = bodies_add(&fixture->bodies, &stone);
    double start_j = fixture_energy_j(&fixture->bodies, id), worst = 0;
    for (int32_t i = 0; i < 10 * SIM_HZ; i++) {
        fixture_run(fixture, 1);
        worst = fmax(worst, fabs(fixture_energy_j(&fixture->bodies, id) - start_j) / start_j);
    }
    /* kinetic + potential energy holds over 10 s of flight */
    CHECK(worst < ENERGY_DRIFT_TOLERANCE);
    printf("  bodies: energy drift over 10 s of flight %.1e of %.0f J\n", worst, start_j);
}

TEST_F(BodiesFixture, spin_is_untouched_in_flight) {
    fixture_fill_with_air(fixture);
    BodySpawn stone = fixture_stone(HIGH_UP_M);
    stone.spin_rad_s = (Vec3){ 11, -40, 3.5f };
    BodyId id = bodies_add(&fixture->bodies, &stone);
    fixture_run(fixture, 10 * SIM_HZ);
    /* no torque in the air: angular momentum I * spin is conserved to the bit */
    CHECK_NEAR(fixture->bodies.spin_x[id], stone.spin_rad_s.x, 0);
    CHECK_NEAR(fixture->bodies.spin_y[id], stone.spin_rad_s.y, 0);
    CHECK_NEAR(fixture->bodies.spin_z[id], stone.spin_rad_s.z, 0);
}

TEST_F(BodiesFixture, flight_does_not_depend_on_the_step_rate) {
    float worst_m = 0;
    for (int32_t r = 0; r < STEP_RATE_COUNT; r++) {
        BodySpawn stone = fixture_stone(2 * FALL_HEIGHT_M);
        stone.vel_mps = (Vec3){ 3, 4, 2 };
        BodyId id = bodies_add(&fixture->bodies, &stone);
        for (int32_t i = 0; i < STEP_RATES_HZ[r]; i++) {
            bodies_step(&fixture->bodies,
                        &(BodySurroundings){ &fixture->ground, &fixture->surface, NULL },
                        1.0f / (float)STEP_RATES_HZ[r]);
        }
        float miss_x = fixture->bodies.pos_x[id] - (stone.pos.x + 3);
        float miss_y = fixture->bodies.pos_y[id] - (stone.pos.y + 4);
        float miss_z = fixture->bodies.pos_z[id] - (stone.pos.z + 2 - FALL_HEIGHT_M);
        worst_m = fmaxf(worst_m, fmaxf(fabsf(miss_x), fmaxf(fabsf(miss_y), fabsf(miss_z))));
        bodies_remove(&fixture->bodies, id);
    }
    /* 1 s of flight ends in the same place at 30 to 240 Hz */
    CHECK(worst_m < RATE_TOLERANCE_M);
    printf("  bodies: 1 s of flight at 30/60/120/144/240 Hz, worst miss %.1e m\n", (double)worst_m);
}

static double stone_terminal_speed_mps(void) {
    const double radius_m = STONE_RADIUS_M, mass_kg = STONE_MASS_KG, pi = PI_F;
    const double air_kgm3 = AIR_DENSITY_KGM3, drag_coefficient = SPHERE_DRAG_COEFFICIENT;
    double drag_area_m2 = drag_coefficient * pi * radius_m * radius_m;
    return sqrt(2 * mass_kg * G_MPS2 / (air_kgm3 * drag_area_m2));
}
