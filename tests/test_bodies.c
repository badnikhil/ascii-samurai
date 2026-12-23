/* the body pool itself: slots, limits, determinism, sleep, kinematic bodies,
 * impact events, the surface map. Flight and contact physics are in
 * test_bodies_flight.c and test_bodies_contact.c. */
#include "selftest.h"

#include <math.h>
#include <string.h>

#include "bodies_fixture.h"
#include "check.h"
#include "rng.h"

#define FALL_HEIGHT_M 4.905f
#define SCRIPT_STEPS 600
#define SCRIPT_STONES 24
#define ABUSE_STEPS 3000
#define ABUSE_SEED 5
#define SUNK_TOLERANCE_M 1e-3f
#define EVENT_TOLERANCE 0.01
#define CROWD (BODIES_IMPACT_CAPACITY + 44)

static const SurfaceProps ELASTIC_ICE = { .friction = 0,
                                          .restitution = 1,
                                          .rolling_resistance = 0 };

static int32_t test_slots_are_reused_after_removal(void);
static int32_t test_a_full_pool_refuses_and_counts(void);
static int32_t test_unphysical_spawns_are_refused(void);
static int32_t test_the_same_inputs_give_the_same_bits(void);
static int32_t test_a_resting_body_sleeps_and_an_impulse_wakes_it(void);
static int32_t test_a_body_slowly_gathering_speed_is_not_put_to_sleep(void);
static int32_t test_a_kinematic_body_goes_where_its_velocity_says(void);
static int32_t test_an_impact_reports_its_speed_and_energy(void);
static int32_t test_impacts_past_the_list_are_counted(void);
static int32_t test_random_abuse_leaves_every_body_finite_and_above_ground(void);
static int32_t test_position_is_interpolated_between_steps(void);
static int32_t test_a_zero_length_step_changes_nothing(void);
static int32_t test_the_material_under_the_contact_sets_the_bounce(void);
static int32_t test_the_lesser_restitution_of_body_and_ground_wins(void);
static uint32_t hash_after_script(uint32_t seed, Bodies *out_bodies);
static BodySpawn random_stone(Rng *rng);
static float rebound_speed_mps(BodiesFixture *f, const SurfaceQuery *surface, BodySpawn stone);

int32_t test_bodies_run(void) {
    return test_slots_are_reused_after_removal() + test_a_full_pool_refuses_and_counts() +
           test_unphysical_spawns_are_refused() + test_the_same_inputs_give_the_same_bits() +
           test_a_resting_body_sleeps_and_an_impulse_wakes_it() +
           test_a_body_slowly_gathering_speed_is_not_put_to_sleep() +
           test_a_kinematic_body_goes_where_its_velocity_says() +
           test_an_impact_reports_its_speed_and_energy() +
           test_impacts_past_the_list_are_counted() +
           test_random_abuse_leaves_every_body_finite_and_above_ground() +
           test_position_is_interpolated_between_steps() +
           test_a_zero_length_step_changes_nothing() +
           test_the_material_under_the_contact_sets_the_bounce() +
           test_the_lesser_restitution_of_body_and_ground_wins() + test_bodies_flight_run() +
           test_bodies_contact_run();
}

static int32_t test_slots_are_reused_after_removal(void) {
    int32_t failures = 0;
    BodiesFixture f;
    if (!fixture_open(&f, SURFACE_HARD_SOIL, VACUUM_KGM3)) {
        return 1;
    }
    BodySpawn stone = fixture_stone(1);
    BodyId first = bodies_add(&f.bodies, &stone), second = bodies_add(&f.bodies, &stone);
    BodyId third = bodies_add(&f.bodies, &stone);
    CHECK(first == 0 && second == 1 && third == 2 && f.bodies.count == 3, "slots fill in order");
    bodies_remove(&f.bodies, second);
    CHECK(f.bodies.count == 2 && f.bodies.awake_count == 2 &&
              !(f.bodies.flags[second] & BODY_ALIVE),
          "a removed body is gone from the pool and from the awake list");
    CHECK(bodies_add(&f.bodies, &stone) == second && f.bodies.slot_end == 3,
          "the next body takes the freed slot");
    fixture_close(&f);
    return failures;
}

static int32_t test_a_full_pool_refuses_and_counts(void) {
    int32_t failures = 0;
    BodiesFixture f;
    if (!fixture_open(&f, SURFACE_HARD_SOIL, VACUUM_KGM3)) {
        return 1;
    }
    BodySpawn stone = fixture_stone(1);
    int32_t refused = 0;
    for (int32_t i = 0; i < FIXTURE_CAPACITY + 3; i++) {
        refused += bodies_add(&f.bodies, &stone) == BODY_NONE;
    }
    fixture_run(&f, FIXTURE_HZ);
    CHECK(refused == 3 && f.bodies.dropped_adds == 3,
          "adds past the capacity are refused, counted");
    CHECK(f.bodies.count == FIXTURE_CAPACITY && f.bodies.slot_end == FIXTURE_CAPACITY,
          "and the pool holds exactly its capacity");
    fixture_close(&f);
    return failures;
}

static int32_t test_unphysical_spawns_are_refused(void) {
    int32_t failures = 0;
    BodiesFixture f;
    if (!fixture_open(&f, SURFACE_HARD_SOIL, VACUUM_KGM3)) {
        return 1;
    }
    BodySpawn lost = fixture_stone(1), sizeless = lost, massless = lost, runaway = lost,
              squat = lost;
    lost.pos.x = NAN;
    sizeless.radius_m = 0;
    massless.mass_kg = -1;
    runaway.vel_mps.z = INFINITY;
    squat.height_m = STONE_RADIUS_M; /* a capsule must be at least its diameter tall */
    const BodySpawn *bad[] = { &lost, &sizeless, &massless, &runaway, &squat };
    for (int32_t i = 0; i < 5; i++) {
        CHECK(bodies_add(&f.bodies, bad[i]) == BODY_NONE, "an unphysical spawn is refused");
    }
    CHECK(f.bodies.count == 0 && f.bodies.dropped_adds == 0, "and is not a full-pool drop");
    fixture_close(&f);
    return failures;
}

static int32_t test_the_same_inputs_give_the_same_bits(void) {
    int32_t failures = 0;
    Bodies first, again, other;
    uint32_t hash_first = hash_after_script(3, &first), hash_again = hash_after_script(3, &again);
    uint32_t hash_other = hash_after_script(4, &other);
    size_t bytes = (size_t)first.slot_end * sizeof(float);
    CHECK(hash_first == hash_again, "the same script twice ends on the same hash");
    CHECK(first.slot_end == again.slot_end && !memcmp(first.pos_x, again.pos_x, bytes) &&
              !memcmp(first.pos_z, again.pos_z, bytes) && !memcmp(first.vel_y, again.vel_y, bytes),
          "and on the same bits in the arrays");
    CHECK(hash_first != hash_other, "another seed ends on another hash");
    bodies_shutdown(&first);
    bodies_shutdown(&again);
    bodies_shutdown(&other);
    return failures;
}

static int32_t test_a_resting_body_sleeps_and_an_impulse_wakes_it(void) {
    int32_t failures = 0;
    BodiesFixture f;
    if (!fixture_open(&f, SURFACE_HARD_SOIL, VACUUM_KGM3)) {
        return 1;
    }
    BodySpawn stone = fixture_stone(0);
    BodyId id = bodies_add(&f.bodies, &stone);
    int32_t sleep_steps = (int32_t)(BODIES_SLEEP_AFTER_S * FIXTURE_HZ);
    fixture_run(&f, sleep_steps);
    CHECK(f.bodies.awake_count == 1, "it stays awake for the first half second at rest");
    fixture_run(&f, 2);
    CHECK(f.bodies.awake_count == 0 && (f.bodies.flags[id] & BODY_ASLEEP), "then it sleeps");
    bodies_apply_impulse(&f.bodies, id, (Vec3){ STONE_MASS_KG, 0, 0 });
    fixture_run(&f, FIXTURE_HZ / 10);
    CHECK(f.bodies.awake_count == 1 && !(f.bodies.flags[id] & BODY_ASLEEP) &&
              f.bodies.pos_x[id] > stone.pos.x,
          "an impulse wakes it and it moves");
    fixture_close(&f);
    return failures;
}

static int32_t test_a_body_slowly_gathering_speed_is_not_put_to_sleep(void) {
    int32_t failures = 0;
    BodiesFixture f;
    if (!fixture_open(&f, SURFACE_HARD_SOIL, VACUUM_KGM3)) { /* rolling resistance 0.02 */
        return 1;
    }
    const float rise_per_m = -0.03f; /* just steep enough to roll: 3.5 cm/s after half a second */
    fixture_incline(&f.ground, rise_per_m);
    Vec3 on_slope = { FIXTURE_X_M, FIXTURE_Y_M, rise_per_m * FIXTURE_X_M + STONE_RADIUS_M };
    BodySpawn stone = body_spawn_sphere(on_slope, STONE_RADIUS_M, STONE_MASS_KG);
    BodyId id = bodies_add(&f.bodies, &stone);
    fixture_run(&f, FIXTURE_HZ / 2 + 2);
    CHECK(fixture_speed_mps(&f.bodies, id) < BODIES_SLEEP_SPEED_MPS && f.bodies.awake_count == 1,
          "slower than the sleep speed for half a second, but speeding up: still awake");
    fixture_run(&f, 3 * FIXTURE_HZ);
    CHECK(fixture_speed_mps(&f.bodies, id) > 2 * BODIES_SLEEP_SPEED_MPS, "and it rolls away");
    fixture_close(&f);
    return failures;
}

static int32_t test_a_kinematic_body_goes_where_its_velocity_says(void) {
    int32_t failures = 0;
    BodiesFixture f;
    if (!fixture_open(&f, SURFACE_HARD_SOIL, BODIES_AIR_DENSITY_KGM3)) {
        return 1;
    }
    BodySpawn walker = fixture_stone(1);
    walker.kinematic = true;
    BodyId id = bodies_add(&f.bodies, &walker);
    bodies_set_velocity(&f.bodies, id, (Vec3){ 1, 2, 0.5f });
    bodies_apply_impulse(&f.bodies, id, (Vec3){ 100, 100, 100 });
    fixture_run(&f, 2 * FIXTURE_HZ);
    Vec3 at = bodies_pos_at(&f.bodies, id, 1);
    CHECK(fixture_near(at.x - walker.pos.x, 2, 1e-4) &&
              fixture_near(at.y - walker.pos.y, 4, 1e-4) &&
              fixture_near(at.z - walker.pos.z, 1, 1e-4),
          "2 s at (1, 2, 0.5) m/s is (2, 4, 1) m: no gravity, no drag, no impulse");
    CHECK(f.bodies.awake_count == 1, "and it never sleeps");
    fixture_close(&f);
    return failures;
}

static int32_t test_an_impact_reports_its_speed_and_energy(void) {
    int32_t failures = 0;
    BodiesFixture f;
    if (!fixture_open(&f, SURFACE_HARD_SOIL, VACUUM_KGM3)) {
        return 1;
    }
    BodySpawn stone = fixture_stone(FALL_HEIGHT_M);
    BodyId id = bodies_add(&f.bodies, &stone);
    int32_t steps = 0;
    while (f.bodies.impact_count == 0 && steps++ < 2 * FIXTURE_HZ) {
        fixture_step(&f);
    }
    const GroundImpact hit = f.bodies.impacts[0];
    const double restitution = SURFACE_HARD_SOIL.restitution, speed_mps = GRAVITY_MPS2;
    double lost_j =
        0.5 * (double)STONE_MASS_KG * speed_mps * speed_mps * (1 - restitution * restitution);
    CHECK(f.bodies.impact_count == 1 && hit.body == id && hit.material == 0,
          "one impact, this body");
    CHECK(fixture_within(hit.normal_speed_mps, speed_mps, EVENT_TOLERANCE), "at 9.81 m/s");
    CHECK(fixture_within(hit.energy_j, lost_j, EVENT_TOLERANCE), "losing (1 - e^2) m v^2 / 2");
    CHECK(fixture_near(hit.pos.z, 0, 1e-3) && fixture_near(hit.pos.x, FIXTURE_X_M, 1e-3),
          "at the point of the ground under it");
    fixture_step(&f);
    CHECK(f.bodies.impact_count == 0, "and the list is cleared by the next step");
    fixture_close(&f);
    return failures;
}

static int32_t test_impacts_past_the_list_are_counted(void) {
    int32_t failures = 0;
    BodiesFixture f;
    fixture_level(&f.ground, 0);
    f.surface = surface_uniform(&SURFACE_HARD_SOIL);
    if (!bodies_init(&f.bodies, &(BodiesConfig){ CROWD, VACUUM_KGM3 })) {
        return 1;
    }
    BodySpawn stone = fixture_stone(1);
    for (int32_t i = 0; i < CROWD; i++) {
        bodies_add(&f.bodies, &stone);
    }
    while (f.bodies.impact_count == 0) {
        fixture_step(&f);
    }
    CHECK(f.bodies.impact_count == BODIES_IMPACT_CAPACITY &&
              f.bodies.dropped_impacts == CROWD - BODIES_IMPACT_CAPACITY,
          "300 stones landing at once: 256 impacts listed, 44 counted as dropped");
    fixture_close(&f);
    return failures;
}

static int32_t test_random_abuse_leaves_every_body_finite_and_above_ground(void) {
    int32_t failures = 0;
    BodiesFixture f;
    if (!fixture_open(&f, SURFACE_HARD_SOIL, BODIES_AIR_DENSITY_KGM3)) {
        return 1;
    }
    World hill;
    world_init(&hill, 1);
    Rng rng;
    rng_seed(&rng, ABUSE_SEED);
    bool all_finite = true;
    float deepest_m = 0;
    for (int32_t step = 0; step < ABUSE_STEPS; step++) {
        BodySpawn stone = random_stone(&rng);
        BodyId victim = (BodyId)(rng_u32(&rng) % FIXTURE_CAPACITY);
        bool alive = victim < f.bodies.slot_end && (f.bodies.flags[victim] & BODY_ALIVE);
        if (step % 7 == 0) {
            bodies_add(&f.bodies, &stone);
        } else if (alive && step % 5 == 0) {
            bodies_remove(&f.bodies, victim);
        } else if (alive) {
            bodies_apply_impulse(&f.bodies, victim, stone.vel_mps);
        }
        bodies_step(&f.bodies, &hill.terrain, &f.surface, FIXTURE_DT_S);
        for (BodyId id = 0; id < f.bodies.slot_end; id++) {
            Vec3 at = bodies_pos_at(&f.bodies, id, 1);
            float sunk_m =
                terrain_height(&hill.terrain, at.x, at.y) - (at.z - f.bodies.radius_m[id]);
            bool live = (f.bodies.flags[id] & BODY_ALIVE) != 0;
            all_finite = all_finite && (!live || isfinite(at.x + at.y + at.z));
            deepest_m = live ? fmaxf(deepest_m, sunk_m) : deepest_m;
        }
    }
    CHECK(all_finite, "3000 steps of random adds, removals and shoves: no NaN, no infinity");
    CHECK(deepest_m < SUNK_TOLERANCE_M, "and nothing ends a step under the ground");
    fixture_close(&f);
    return failures;
}

static int32_t test_position_is_interpolated_between_steps(void) {
    int32_t failures = 0;
    BodiesFixture f;
    if (!fixture_open(&f, SURFACE_HARD_SOIL, VACUUM_KGM3)) {
        return 1;
    }
    BodySpawn stone = fixture_stone(10);
    stone.vel_mps = (Vec3){ 6, 0, 0 };
    BodyId id = bodies_add(&f.bodies, &stone);
    fixture_step(&f);
    float before_x = bodies_pos_at(&f.bodies, id, 0).x, after_x = bodies_pos_at(&f.bodies, id, 1).x;
    CHECK(before_x == stone.pos.x && fixture_near(after_x - before_x, 0.1, 1e-5),
          "alpha 0 is the previous step, alpha 1 the present one");
    CHECK(fixture_near(bodies_pos_at(&f.bodies, id, 0.5f).x - before_x, 0.05, 1e-5),
          "alpha 0.5 is half way");
    fixture_close(&f);
    return failures;
}

static int32_t test_a_zero_length_step_changes_nothing(void) {
    int32_t failures = 0;
    BodiesFixture f;
    if (!fixture_open(&f, SURFACE_HARD_SOIL, BODIES_AIR_DENSITY_KGM3)) {
        return 1;
    }
    BodySpawn flying = fixture_stone(3), resting = fixture_stone(0);
    flying.vel_mps = (Vec3){ 2, -1, 4 };
    bodies_add(&f.bodies, &flying);
    bodies_add(&f.bodies, &resting);
    fixture_run(&f, 3);
    uint32_t before = bodies_hash(&f.bodies);
    bodies_step(&f.bodies, &f.ground, &f.surface, 0);
    CHECK(bodies_hash(&f.bodies) == before,
          "dt = 0 leaves a flying and a resting body as they were");
    fixture_close(&f);
    return failures;
}

static int32_t test_the_material_under_the_contact_sets_the_bounce(void) {
    int32_t failures = 0;
    BodiesFixture f;
    if (!fixture_open(&f, SURFACE_HARD_SOIL, VACUUM_KGM3)) {
        return 1;
    }
    const SurfaceProps materials[] = { ELASTIC_ICE, SURFACE_HARD_SOIL };
    const uint8_t west_ice_east_soil[] = { 0, 1 };
    SurfaceQuery map = { materials, west_ice_east_soil, 2, 1, 2.0f / TERRAIN_W };
    BodySpawn west = fixture_stone(1), east = west;
    east.pos.x = TERRAIN_W - FIXTURE_X_M;
    CHECK(surface_material_at(&map, west.pos.x, west.pos.y) == 0 &&
              surface_material_at(&map, east.pos.x, east.pos.y) == 1,
          "the map gives ice in the west half and soil in the east half");
    double fall_mps = sqrt(2 * (double)GRAVITY_MPS2 * 1);
    const double soil_restitution = SURFACE_HARD_SOIL.restitution;
    CHECK(fixture_within(rebound_speed_mps(&f, &map, west), fall_mps, EVENT_TOLERANCE),
          "a stone comes back off the ice as fast as it hit");
    CHECK(fixture_within(rebound_speed_mps(&f, &map, east), soil_restitution * fall_mps,
                         EVENT_TOLERANCE),
          "and off the soil at 0.3 of that");
    fixture_close(&f);
    return failures;
}

static int32_t test_the_lesser_restitution_of_body_and_ground_wins(void) {
    int32_t failures = 0;
    BodiesFixture f;
    if (!fixture_open(&f, ELASTIC_ICE, VACUUM_KGM3)) {
        return 1;
    }
    BodySpawn dull = fixture_stone(1);
    dull.restitution = 0.5f;
    double fall_mps = sqrt(2 * (double)GRAVITY_MPS2 * 1);
    CHECK(fixture_within(rebound_speed_mps(&f, &f.surface, dull), 0.5 * fall_mps, EVENT_TOLERANCE),
          "a body of restitution 0.5 on a perfectly elastic floor rebounds at half speed");
    fixture_close(&f);
    return failures;
}

/* stones thrown at the engine's hill in air, one shoved and one removed on the way */
static uint32_t hash_after_script(uint32_t seed, Bodies *out_bodies) {
    World hill;
    world_init(&hill, seed);
    SurfaceQuery soil = surface_uniform(&SURFACE_HARD_SOIL);
    if (!bodies_init(out_bodies, &(BodiesConfig){ FIXTURE_CAPACITY, BODIES_AIR_DENSITY_KGM3 })) {
        return 0;
    }
    Rng rng;
    rng_seed(&rng, seed);
    for (int32_t i = 0; i < SCRIPT_STONES; i++) {
        BodySpawn stone = random_stone(&rng);
        bodies_add(out_bodies, &stone);
    }
    for (int32_t step = 0; step < SCRIPT_STEPS; step++) {
        if (step == SCRIPT_STEPS / 3) {
            bodies_apply_impulse(out_bodies, 5, (Vec3){ 1, 2, 3 });
        }
        if (step == SCRIPT_STEPS / 2) {
            bodies_remove(out_bodies, 7);
        }
        bodies_step(out_bodies, &hill.terrain, &soil, FIXTURE_DT_S);
    }
    return bodies_hash(out_bodies);
}

/* over the engine's hill, moving and spinning */
static BodySpawn random_stone(Rng *rng) {
    Vec3 from = { 54 + 20 * rng_unit(rng), 54 + 20 * rng_unit(rng), 3 + 4 * rng_unit(rng) };
    BodySpawn stone = body_spawn_sphere(from, STONE_RADIUS_M, STONE_MASS_KG);
    stone.vel_mps = (Vec3){ 16 * rng_unit(rng) - 8, 16 * rng_unit(rng) - 8, 6 * rng_unit(rng) };
    stone.spin_rad_s = (Vec3){ 60 * rng_unit(rng) - 30, 60 * rng_unit(rng) - 30, 0 };
    return stone;
}

/* drops `stone` on level ground and returns its upward speed just after the first impact */
static float rebound_speed_mps(BodiesFixture *f, const SurfaceQuery *surface, BodySpawn stone) {
    BodyId id = bodies_add(&f->bodies, &stone);
    int32_t steps = 0;
    do { /* step first: the list still holds the impacts of whatever was dropped before */
        bodies_step(&f->bodies, &f->ground, surface, FIXTURE_DT_S);
    } while (f->bodies.impact_count == 0 && ++steps < 2 * FIXTURE_HZ);
    /* the step ended a moment after the impact, a little higher and slower: v0^2 = v^2 + 2 g h */
    float risen_m = f->bodies.pos_z[id] - STONE_RADIUS_M, rising_mps = f->bodies.vel_z[id];
    float rebound_mps = sqrtf(rising_mps * rising_mps + 2 * GRAVITY_MPS2 * risen_m);
    bodies_remove(&f->bodies, id);
    return rebound_mps;
}
