/* bodies in the air: free fall, projectiles, drag, momentum, energy, spin, and
 * independence of the step rate, each against its textbook value */
#include <math.h>

#include "bodies_fixture.h"
#include "check.h"

#define PI_F 3.14159265f
#define FALL_HEIGHT_M 4.905f    /* one second of free fall: g / 2 */
#define FALL_TOLERANCE 1e-4     /* ten times tighter than the 0.1 % the task asks for */
#define TEXTBOOK_TOLERANCE 1e-3 /* 0.1 % */
#define LAUNCH_SPEED_MPS 10.0f
#define LAUNCH_ANGLE_RAD (PI_F / 4)
#define HIGH_UP_M 9000.0f          /* room to fall for a minute without landing */
#define ROOM_FOR_10_S_M 400.0f     /* enough for the 10 s flights; float32 is finer down here */
#define TERMINAL_TOLERANCE 1e-3    /* the task allows 2 % */
#define FEATHER_DRAG_AREA_M2 49.0f /* with 0.3 kg in air: drag 100 per metre */
#define FEATHER_TERMINAL_TOLERANCE 0.05 /* gravity * dt is half its terminal speed: see the doc */
#define ENERGY_DRIFT_TOLERANCE 1e-4     /* float32 velocity again: 3.6e-5 measured over 600 steps */
#define MOMENTUM_TOLERANCE 1e-4         /* float32 velocity: up to half an ulp of error per step */
#define RATE_TOLERANCE_M 5e-4f

static const double G_MPS2 = GRAVITY_MPS2;
static const int32_t STEP_RATES_HZ[] = { 30, 60, 120, 144, 240 };
#define STEP_RATE_COUNT (int32_t)(sizeof STEP_RATES_HZ / sizeof STEP_RATES_HZ[0])

static int32_t test_free_fall_covers_half_g_t_squared(void);
static int32_t test_a_fall_of_4_905_m_takes_one_second(void);
static int32_t test_projectile_lands_at_its_range(void);
static int32_t test_projectile_peaks_at_its_apex(void);
static int32_t test_stone_reaches_its_terminal_speed(void);
static int32_t test_falling_with_drag_follows_the_tanh_law(void);
static int32_t test_drag_is_stable_far_past_the_explicit_limit(void);
static int32_t test_momentum_changes_by_weight_times_time(void);
static int32_t test_energy_is_conserved_in_a_vacuum(void);
static int32_t test_spin_is_untouched_in_flight(void);
static int32_t test_flight_does_not_depend_on_the_step_rate(void);
static double stone_terminal_speed_mps(void);

int32_t test_bodies_flight_run(void) {
    return test_free_fall_covers_half_g_t_squared() + test_a_fall_of_4_905_m_takes_one_second() +
           test_projectile_lands_at_its_range() + test_projectile_peaks_at_its_apex() +
           test_stone_reaches_its_terminal_speed() + test_falling_with_drag_follows_the_tanh_law() +
           test_drag_is_stable_far_past_the_explicit_limit() +
           test_momentum_changes_by_weight_times_time() + test_energy_is_conserved_in_a_vacuum() +
           test_spin_is_untouched_in_flight() + test_flight_does_not_depend_on_the_step_rate();
}

static int32_t test_free_fall_covers_half_g_t_squared(void) {
    int32_t failures = 0;
    BodiesFixture f;
    if (!fixture_open(&f, SURFACE_HARD_SOIL, VACUUM_KGM3)) {
        return 1;
    }
    BodySpawn stone = fixture_stone(2 * FALL_HEIGHT_M);
    BodyId id = bodies_add(&f.bodies, &stone);
    fixture_run(&f, FIXTURE_HZ);
    double fallen_m = (double)(stone.pos.z - f.bodies.pos_z[id]);
    CHECK(fixture_within(fallen_m, FALL_HEIGHT_M, FALL_TOLERANCE), "1 s of free fall is 4.905 m");
    CHECK(fixture_within(-f.bodies.vel_z[id], GRAVITY_MPS2, FALL_TOLERANCE),
          "and ends at 9.81 m/s");
    printf("  bodies: free fall 1 s = %.6f m (4.905000), %.5f m/s\n", fallen_m,
           (double)-f.bodies.vel_z[id]);
    fixture_close(&f);
    return failures;
}

static int32_t test_a_fall_of_4_905_m_takes_one_second(void) {
    int32_t failures = 0;
    BodiesFixture f;
    if (!fixture_open(&f, SURFACE_HARD_SOIL, VACUUM_KGM3)) {
        return 1;
    }
    BodySpawn stone = fixture_stone(FALL_HEIGHT_M);
    bodies_add(&f.bodies, &stone);
    int32_t steps = 0;
    while (f.bodies.impact_count == 0 && steps < 2 * FIXTURE_HZ) {
        fixture_step(&f);
        steps++;
    }
    CHECK(steps >= FIXTURE_HZ - 1 && steps <= FIXTURE_HZ + 1, "lands after 1.000 s +/- one step");
    CHECK(f.bodies.impact_count == 1 && fixture_within(f.bodies.impacts[0].normal_speed_mps,
                                                       GRAVITY_MPS2, TEXTBOOK_TOLERANCE),
          "and hits at 9.81 m/s");
    printf("  bodies: 4.905 m fall lands in step %d of %d\n", steps, FIXTURE_HZ);
    fixture_close(&f);
    return failures;
}

static int32_t test_projectile_lands_at_its_range(void) {
    int32_t failures = 0;
    BodiesFixture f;
    if (!fixture_open(&f, SURFACE_HARD_SOIL, VACUUM_KGM3)) {
        return 1;
    }
    BodySpawn stone = fixture_stone(0);
    stone.vel_mps = (Vec3){ LAUNCH_SPEED_MPS * cosf(LAUNCH_ANGLE_RAD), 0,
                            LAUNCH_SPEED_MPS * sinf(LAUNCH_ANGLE_RAD) };
    bodies_add(&f.bodies, &stone);
    int32_t steps = 0;
    while (f.bodies.impact_count == 0 && steps < 4 * FIXTURE_HZ) {
        fixture_step(&f);
        steps++;
    }
    const double speed_mps = LAUNCH_SPEED_MPS, angle_rad = LAUNCH_ANGLE_RAD;
    double range_m = speed_mps * speed_mps * sin(2 * angle_rad) / G_MPS2;
    double time_s = 2 * speed_mps * sin(angle_rad) / G_MPS2;
    double landed_m = (double)(f.bodies.impacts[0].pos.x - stone.pos.x);
    CHECK(f.bodies.impact_count == 1 && fixture_within(landed_m, range_m, TEXTBOOK_TOLERANCE),
          "range is v^2 sin(2 theta) / g");
    CHECK(fixture_near(steps, ceil(time_s * FIXTURE_HZ), 1), "flight time is 2 v sin(theta) / g");
    printf("  bodies: projectile range %.5f m (%.5f), landed in step %d (%.2f)\n", landed_m,
           range_m, steps, time_s * FIXTURE_HZ);
    fixture_close(&f);
    return failures;
}

static int32_t test_projectile_peaks_at_its_apex(void) {
    int32_t failures = 0;
    BodiesFixture f;
    if (!fixture_open(&f, SURFACE_HARD_SOIL, VACUUM_KGM3)) {
        return 1;
    }
    BodySpawn stone = fixture_stone(0);
    float rise_mps = LAUNCH_SPEED_MPS * sinf(LAUNCH_ANGLE_RAD);
    stone.vel_mps = (Vec3){ LAUNCH_SPEED_MPS * cosf(LAUNCH_ANGLE_RAD), 0, rise_mps };
    BodyId id = bodies_add(&f.bodies, &stone);
    float top_z = stone.pos.z;
    for (int32_t i = 0; i < FIXTURE_HZ; i++) {
        fixture_step(&f);
        top_z = fmaxf(top_z, f.bodies.pos_z[id]);
    }
    const double rise = rise_mps;
    CHECK(fixture_within(top_z - stone.pos.z, rise * rise / (2 * G_MPS2), TEXTBOOK_TOLERANCE),
          "apex is (v sin theta)^2 / 2g");
    fixture_close(&f);
    return failures;
}

static int32_t test_stone_reaches_its_terminal_speed(void) {
    int32_t failures = 0;
    BodiesFixture f;
    if (!fixture_open(&f, SURFACE_HARD_SOIL, BODIES_AIR_DENSITY_KGM3)) {
        return 1;
    }
    BodySpawn stone = fixture_stone(HIGH_UP_M);
    BodyId id = bodies_add(&f.bodies, &stone);
    fixture_run(&f, 60 * FIXTURE_HZ);
    double terminal_mps = stone_terminal_speed_mps();
    CHECK(fixture_within(-f.bodies.vel_z[id], terminal_mps, TERMINAL_TOLERANCE),
          "terminal speed is sqrt(2 m g / (rho Cd A)), 60 m/s for the stone");
    printf("  bodies: stone terminal speed %.4f m/s (%.4f)\n", (double)-f.bodies.vel_z[id],
           terminal_mps);
    fixture_close(&f);
    return failures;
}

static int32_t test_falling_with_drag_follows_the_tanh_law(void) {
    int32_t failures = 0;
    BodiesFixture f;
    if (!fixture_open(&f, SURFACE_HARD_SOIL, BODIES_AIR_DENSITY_KGM3)) {
        return 1;
    }
    BodySpawn stone = fixture_stone(ROOM_FOR_10_S_M);
    BodyId id = bodies_add(&f.bodies, &stone);
    const double fall_s = 3;
    fixture_run(&f, (int32_t)fall_s * FIXTURE_HZ);
    double terminal_mps = stone_terminal_speed_mps();
    double pace = G_MPS2 * fall_s / terminal_mps;
    double speed_mps = terminal_mps * tanh(pace);
    double fallen_m = terminal_mps * terminal_mps / G_MPS2 * log(cosh(pace));
    CHECK(fixture_within(-f.bodies.vel_z[id], speed_mps, TEXTBOOK_TOLERANCE),
          "speed is vt tanh(g t / vt)");
    CHECK(fixture_within(stone.pos.z - f.bodies.pos_z[id], fallen_m, TEXTBOOK_TOLERANCE),
          "distance is vt^2 / g ln cosh(g t / vt)");
    fixture_close(&f);
    return failures;
}

/* explicit drag reverses the velocity when drag * speed * dt > 2; here it is 166 */
static int32_t test_drag_is_stable_far_past_the_explicit_limit(void) {
    int32_t failures = 0;
    BodiesFixture f;
    if (!fixture_open(&f, SURFACE_HARD_SOIL, BODIES_AIR_DENSITY_KGM3)) {
        return 1;
    }
    BodySpawn feather = fixture_stone(HIGH_UP_M);
    feather.drag_area_m2 = FEATHER_DRAG_AREA_M2;
    feather.vel_mps = (Vec3){ 100, 0, 0 };
    BodyId id = bodies_add(&f.bodies, &feather);
    bool never_reversed = true, never_sped_up = true;
    float speed_mps = fixture_speed_mps(&f.bodies, id);
    for (int32_t i = 0; i < 2 * FIXTURE_HZ; i++) {
        fixture_step(&f);
        never_reversed = never_reversed && f.bodies.vel_x[id] >= 0;
        never_sped_up = never_sped_up && f.bodies.vel_x[id] <= speed_mps;
        speed_mps = f.bodies.vel_x[id];
    }
    const double drag_per_m = f.bodies.drag_per_m[id];
    double terminal_mps = sqrt(G_MPS2 / drag_per_m);
    CHECK(never_reversed && never_sped_up, "strong drag only ever slows the body");
    CHECK(fixture_within(-f.bodies.vel_z[id], terminal_mps, FEATHER_TERMINAL_TOLERANCE),
          "and it still settles at its terminal speed");
    printf("  bodies: drag * speed * dt = %.0f at launch: terminal %.4f m/s (%.4f)\n",
           drag_per_m * 100 * (double)FIXTURE_DT_S, (double)-f.bodies.vel_z[id], terminal_mps);
    fixture_close(&f);
    return failures;
}

static int32_t test_momentum_changes_by_weight_times_time(void) {
    int32_t failures = 0;
    BodiesFixture f;
    if (!fixture_open(&f, SURFACE_HARD_SOIL, VACUUM_KGM3)) {
        return 1;
    }
    BodySpawn stone = fixture_stone(ROOM_FOR_10_S_M);
    stone.vel_mps = (Vec3){ 7, -3, 12 };
    BodyId id = bodies_add(&f.bodies, &stone);
    const int32_t seconds = 10;
    fixture_run(&f, seconds * FIXTURE_HZ);
    const double mass_kg = STONE_MASS_KG, gained_mps = f.bodies.vel_z[id] - stone.vel_mps.z;
    double impulse_ns = mass_kg * gained_mps, weight_times_time = -mass_kg * G_MPS2 * seconds;
    CHECK(f.bodies.vel_x[id] == stone.vel_mps.x && f.bodies.vel_y[id] == stone.vel_mps.y,
          "horizontal momentum is conserved to the bit");
    CHECK(fixture_within(impulse_ns, weight_times_time, MOMENTUM_TOLERANCE),
          "vertical momentum changes by m g t");
    printf("  bodies: momentum after 10 s of flight %.6f N s (%.6f)\n", impulse_ns,
           weight_times_time);
    fixture_close(&f);
    return failures;
}

static int32_t test_energy_is_conserved_in_a_vacuum(void) {
    int32_t failures = 0;
    BodiesFixture f;
    if (!fixture_open(&f, SURFACE_HARD_SOIL, VACUUM_KGM3)) {
        return 1;
    }
    BodySpawn stone = fixture_stone(ROOM_FOR_10_S_M);
    stone.vel_mps = (Vec3){ 7, -3, 12 };
    BodyId id = bodies_add(&f.bodies, &stone);
    double start_j = fixture_energy_j(&f.bodies, id), worst = 0;
    for (int32_t i = 0; i < 10 * FIXTURE_HZ; i++) {
        fixture_step(&f);
        worst = fmax(worst, fabs(fixture_energy_j(&f.bodies, id) - start_j) / start_j);
    }
    CHECK(worst < ENERGY_DRIFT_TOLERANCE, "kinetic + potential energy holds over 10 s of flight");
    printf("  bodies: energy drift over 10 s of flight %.1e of %.0f J\n", worst, start_j);
    fixture_close(&f);
    return failures;
}

static int32_t test_spin_is_untouched_in_flight(void) {
    int32_t failures = 0;
    BodiesFixture f;
    if (!fixture_open(&f, SURFACE_HARD_SOIL, BODIES_AIR_DENSITY_KGM3)) {
        return 1;
    }
    BodySpawn stone = fixture_stone(HIGH_UP_M);
    stone.spin_rad_s = (Vec3){ 11, -40, 3.5f };
    BodyId id = bodies_add(&f.bodies, &stone);
    fixture_run(&f, 10 * FIXTURE_HZ);
    CHECK(f.bodies.spin_x[id] == stone.spin_rad_s.x && f.bodies.spin_y[id] == stone.spin_rad_s.y &&
              f.bodies.spin_z[id] == stone.spin_rad_s.z,
          "no torque in the air: angular momentum I * spin is conserved to the bit");
    fixture_close(&f);
    return failures;
}

static int32_t test_flight_does_not_depend_on_the_step_rate(void) {
    int32_t failures = 0;
    BodiesFixture f;
    if (!fixture_open(&f, SURFACE_HARD_SOIL, VACUUM_KGM3)) {
        return 1;
    }
    float worst_m = 0;
    for (int32_t r = 0; r < STEP_RATE_COUNT; r++) {
        BodySpawn stone = fixture_stone(2 * FALL_HEIGHT_M);
        stone.vel_mps = (Vec3){ 3, 4, 2 };
        BodyId id = bodies_add(&f.bodies, &stone);
        for (int32_t i = 0; i < STEP_RATES_HZ[r]; i++) {
            bodies_step(&f.bodies, &f.ground, &f.surface, 1.0f / (float)STEP_RATES_HZ[r]);
        }
        float miss_x = f.bodies.pos_x[id] - (stone.pos.x + 3);
        float miss_y = f.bodies.pos_y[id] - (stone.pos.y + 4);
        float miss_z = f.bodies.pos_z[id] - (stone.pos.z + 2 - FALL_HEIGHT_M);
        worst_m = fmaxf(worst_m, fmaxf(fabsf(miss_x), fmaxf(fabsf(miss_y), fabsf(miss_z))));
        bodies_remove(&f.bodies, id);
    }
    CHECK(worst_m < RATE_TOLERANCE_M, "1 s of flight ends in the same place at 30 to 240 Hz");
    printf("  bodies: 1 s of flight at 30/60/120/144/240 Hz, worst miss %.1e m\n", (double)worst_m);
    fixture_close(&f);
    return failures;
}

static double stone_terminal_speed_mps(void) {
    const double radius_m = STONE_RADIUS_M, mass_kg = STONE_MASS_KG, pi = PI_F;
    const double air_kgm3 = BODIES_AIR_DENSITY_KGM3, drag_coefficient = SPHERE_DRAG_COEFFICIENT;
    double drag_area_m2 = drag_coefficient * pi * radius_m * radius_m;
    return sqrt(2 * mass_kg * G_MPS2 / (air_kgm3 * drag_area_m2));
}
