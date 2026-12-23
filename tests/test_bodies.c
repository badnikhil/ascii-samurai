/* the body pool itself: slots, limits, determinism, sleep, kinematic bodies,
 * impact events, the surface map. Flight and contact physics are in
 * test_bodies_flight.c and test_bodies_contact.c. */

#include <math.h>
#include <string.h>

#include "bodies_fixture.h"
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

static uint32_t hash_after_script(const Terrain *hill, uint32_t seed, Bodies *out_bodies);
static bool hash_moved(const Bodies *bodies, uint32_t *last_hash);
static BodySpawn random_stone(Rng *rng);
static float rebound_speed_mps(BodiesFixture *f, const SurfaceQuery *surface, BodySpawn stone);

TEST_F(BodiesFixture, slots_are_reused_after_removal) {
    BodySpawn stone = fixture_stone(1);
    BodyId first = bodies_add(&fixture->bodies, &stone),
           second = bodies_add(&fixture->bodies, &stone);
    BodyId third = bodies_add(&fixture->bodies, &stone);
    CHECK_INT(first, 0);
    CHECK_INT(second, 1);
    CHECK_INT(third, 2);
    CHECK_INT(fixture->bodies.count, 3);
    bodies_remove(&fixture->bodies, second);
    /* a removed body is gone from the pool and from the awake list */
    CHECK_INT(fixture->bodies.count, 2);
    CHECK_INT(fixture->bodies.awake_count, 2);
    CHECK(!(fixture->bodies.flags[second] & BODY_ALIVE));
    /* the next body takes the freed slot */
    CHECK_INT(bodies_add(&fixture->bodies, &stone), second);
    CHECK_INT(fixture->bodies.slot_end, 3);
}

TEST_F(BodiesFixture, a_full_pool_refuses_and_counts) {
    BodySpawn stone = fixture_stone(1);
    int32_t refused = 0;
    for (int32_t i = 0; i < FIXTURE_CAPACITY + 3; i++) {
        refused += bodies_add(&fixture->bodies, &stone) == BODY_NONE;
    }
    fixture_run(fixture, SIM_HZ);
    CHECK_INT(refused, 3);
    CHECK_INT(fixture->bodies.dropped_adds, 3);
    CHECK_INT(fixture->bodies.count, FIXTURE_CAPACITY);
    CHECK_INT(fixture->bodies.slot_end, FIXTURE_CAPACITY);
}

TEST_F(BodiesFixture, unphysical_spawns_are_refused) {
    const BodySpawn good = fixture_stone(1);
    BodySpawn bad[17];
    for (int32_t i = 0; i < 17; i++) {
        bad[i] = good;
    }
    bad[0].pos.x = NAN;
    bad[1].pos.z = 2 * BODIES_MAX_COORDINATE_M;
    bad[2].vel_mps.z = -INFINITY;
    bad[3].vel_mps.y = 1.01f * BODIES_MAX_SPEED_MPS;
    bad[4].spin_rad_s.x = NAN;
    bad[5].spin_rad_s.y = 1.01f * BODIES_MAX_SPEED_MPS / STONE_RADIUS_M;
    bad[6].radius_m = 0;
    bad[7].radius_m = NAN;
    bad[8].mass_kg = -1;
    bad[9].mass_kg = INFINITY;
    bad[10].mass_kg = 1e-39f; /* finite, but one over it is not */
    bad[11].restitution = 1.01f;
    bad[12].friction = NAN;
    bad[13].drag_area_m2 = -1;
    bad[14].drag_area_m2 = 1e38f; /* finite, but the drag per kilogram is not */
    bad[14].mass_kg = 1e-3f;
    bad[15].height_m = STONE_RADIUS_M; /* a capsule must be at least its diameter tall */
    bad[16].height_m = NAN;
    fixture_fill_with_air(fixture);
    for (int32_t i = 0; i < 17; i++) {
        CHECK_INT(bodies_add(&fixture->bodies, &bad[i]), BODY_NONE);
    }
    CHECK_INT(fixture->bodies.count, 0);
    CHECK_INT(fixture->bodies.dropped_adds, 0); /* that counts a full pool */
    CHECK_INT(bodies_add(&fixture->bodies, &good), 0);
}

TEST_F(BodiesFixture, impulses_and_velocities_that_are_no_motion_change_nothing) {
    BodySpawn stone = fixture_stone(1);
    BodyId id = bodies_add(&fixture->bodies, &stone);
    uint32_t before = bodies_hash(&fixture->bodies);
    const Vec3 bad[] = { { NAN, 0, 0 },
                         { 0, INFINITY, 0 },
                         { 0, 0, -INFINITY },
                         { 1e38f, 1e38f, 0 },
                         { 0, 0, 1.01f * BODIES_MAX_SPEED_MPS } };
    for (int32_t i = 0; i < 5; i++) {
        CHECK(!bodies_set_velocity(&fixture->bodies, id, bad[i]));
        CHECK(!bodies_apply_impulse(&fixture->bodies, id, bad[i]));
    }
    CHECK_INT(bodies_hash(&fixture->bodies), before);
    CHECK(bodies_set_velocity(&fixture->bodies, id, (Vec3){ 0, 0, BODIES_MAX_SPEED_MPS }));
    CHECK(!bodies_apply_impulse(&fixture->bodies, id, (Vec3){ 0, 0, 1000 })); /* one push more */
}

/* as far out, as fast and as small as the pool takes, one of them buried: numbers after 10 s */
TEST_F(BodiesFixture, bodies_at_the_limits_stay_finite) {
    fixture_hill(fixture);
    const float far_m = 0.5f * BODIES_MAX_COORDINATE_M, fast_mps = 0.5f * BODIES_MAX_SPEED_MPS;
    const Vec3 places[] = {
        { 64, 64, 5 }, { far_m, -far_m, 5 }, { 0, 0, far_m }, { 64, 64, -far_m }
    };
    const Vec3 motions[] = { { fast_mps, fast_mps, -fast_mps }, { 0, 0, -fast_mps }, { 0, 0, 0 } };
    const float radii_m[] = { BODIES_MIN_RADIUS_M, 1, 1000 };
    for (int32_t i = 0; i < 36; i++) {
        BodySpawn body = body_spawn_sphere(places[i % 4], radii_m[i / 12], 1);
        body.vel_mps = motions[i / 4 % 3];
        body.spin_rad_s.x = fast_mps / body.radius_m;
        CHECK(bodies_add(&fixture->bodies, &body) != BODY_NONE);
    }
    fixture_run(fixture, 10 * SIM_HZ);
    int32_t not_finite = 0;
    for (BodyId id = 0; id < fixture->bodies.slot_end; id++) {
        Vec3 at = bodies_pos_at(&fixture->bodies, id, 1);
        not_finite += !isfinite(at.x + at.y + at.z + fixture_speed_mps(&fixture->bodies, id) +
                                fixture_spin_rad_s(&fixture->bodies, id));
    }
    CHECK_INT(not_finite, 0);
}

/* every field that a step, an impact or a later add reads */
TEST_F(BodiesFixture, hash_sees_everything_that_decides_what_happens_next) {
    Bodies *b = &fixture->bodies;
    BodySpawn stone = fixture_stone(1);
    stone.vel_mps = (Vec3){ 1, 2, 3 };
    for (int32_t i = 0; i < 4; i++) {
        bodies_add(b, &stone);
    }
    bodies_remove(b, 0);
    bodies_remove(b, 1); /* slots 2 and 3 awake, 0 and 1 free */
    float *fields[] = { b->pos_x,       b->pos_y,    b->pos_z,      b->vel_x,
                        b->vel_y,       b->vel_z,    b->spin_x,     b->spin_y,
                        b->spin_z,      b->radius_m, b->drag_per_m, b->roll_factor,
                        b->restitution, b->friction, b->still_s,    b->mass_kg };
    uint32_t hash = bodies_hash(b);
    for (size_t i = 0; i < sizeof fields / sizeof fields[0]; i++) {
        fields[i][3] += 0.5f;
        CHECK(hash_moved(b, &hash));
    }
    b->flags[3] ^= BODY_GROUNDED;
    CHECK(hash_moved(b, &hash));
    b->awake[0] = 3;
    b->awake[1] = 2;
    CHECK(hash_moved(b, &hash));
    b->free_slots[0] = 1;
    b->free_slots[1] = 0;
    CHECK(hash_moved(b, &hash));
    b->air_density_kgm3 += 1;
    CHECK(hash_moved(b, &hash));
    b->pos_x[0] += 1; /* a free slot */
    CHECK(!hash_moved(b, &hash));
}

/* the pool's own recorded hash: 24 stones over the hill for 10 s */
TEST_F(BodiesFixture, scripted_stones_match_the_golden_hash) {
    fixture_hill(fixture);
    Bodies bodies;
    CHECK_GOLDEN("stones_over_the_hill_600_steps", hash_after_script(&fixture->ground, 3, &bodies));
    bodies_shutdown(&bodies);
}

TEST_F(BodiesFixture, the_same_inputs_give_the_same_bits) {
    fixture_hill(fixture);
    Bodies first, again, other;
    uint32_t hash_first = hash_after_script(&fixture->ground, 3, &first);
    uint32_t hash_again = hash_after_script(&fixture->ground, 3, &again);
    uint32_t hash_other = hash_after_script(&fixture->ground, 4, &other);
    size_t bytes = (size_t)first.slot_end * sizeof(float);
    CHECK_INT(hash_again, hash_first);
    CHECK_INT(again.slot_end, first.slot_end);
    CHECK(!memcmp(first.pos_x, again.pos_x, bytes));
    CHECK(!memcmp(first.pos_z, again.pos_z, bytes));
    CHECK(!memcmp(first.vel_y, again.vel_y, bytes));
    CHECK(hash_first != hash_other);
    bodies_shutdown(&first);
    bodies_shutdown(&again);
    bodies_shutdown(&other);
}

TEST_F(BodiesFixture, a_resting_body_sleeps_and_an_impulse_wakes_it) {
    BodySpawn stone = fixture_stone(0);
    BodyId id = bodies_add(&fixture->bodies, &stone);
    int32_t sleep_steps = (int32_t)(BODIES_SLEEP_AFTER_S * SIM_HZ);
    fixture_run(fixture, sleep_steps);
    /* it stays awake for the first half second at rest */
    CHECK_INT(fixture->bodies.awake_count, 1);
    fixture_run(fixture, 2);
    /* then it sleeps */
    CHECK_INT(fixture->bodies.awake_count, 0);
    CHECK(fixture->bodies.flags[id] & BODY_ASLEEP);
    bodies_apply_impulse(&fixture->bodies, id, (Vec3){ STONE_MASS_KG, 0, 0 });
    fixture_run(fixture, SIM_HZ / 10);
    /* an impulse wakes it and it moves */
    CHECK_INT(fixture->bodies.awake_count, 1);
    CHECK(!(fixture->bodies.flags[id] & BODY_ASLEEP));
    CHECK(fixture->bodies.pos_x[id] > stone.pos.x);
}

TEST_F(BodiesFixture, a_body_slowly_gathering_speed_is_not_put_to_sleep) {
    /* rolling resistance 0.02 */
    const float rise_per_m = -0.03f; /* just steep enough to roll: 3.5 cm/s after half a second */
    fixture_incline(fixture, rise_per_m);
    Vec3 on_slope = { FIXTURE_X_M, FIXTURE_Y_M, rise_per_m * FIXTURE_X_M + STONE_RADIUS_M };
    BodySpawn stone = body_spawn_sphere(on_slope, STONE_RADIUS_M, STONE_MASS_KG);
    BodyId id = bodies_add(&fixture->bodies, &stone);
    fixture_run(fixture, SIM_HZ / 2 + 2);
    /* slower than the sleep speed for half a second, but speeding up: still awake */
    CHECK(fixture_speed_mps(&fixture->bodies, id) < BODIES_SLEEP_SPEED_MPS);
    CHECK_INT(fixture->bodies.awake_count, 1);
    fixture_run(fixture, 3 * SIM_HZ);
    /* and it rolls away */
    CHECK(fixture_speed_mps(&fixture->bodies, id) > 2 * BODIES_SLEEP_SPEED_MPS);
}

TEST_F(BodiesFixture, a_kinematic_body_goes_where_its_velocity_says) {
    fixture_fill_with_air(fixture);
    BodySpawn walker = fixture_stone(1);
    walker.kinematic = true;
    BodyId id = bodies_add(&fixture->bodies, &walker);
    bodies_set_velocity(&fixture->bodies, id, (Vec3){ 1, 2, 0.5f });
    bodies_apply_impulse(&fixture->bodies, id, (Vec3){ 100, 100, 100 });
    fixture_run(fixture, 2 * SIM_HZ);
    Vec3 at = bodies_pos_at(&fixture->bodies, id, 1);
    /* 2 s at (1, 2, 0.5) m/s is (2, 4, 1) m: no gravity, no drag, no impulse */
    CHECK_NEAR(at.x - walker.pos.x, 2, 1e-4);
    CHECK_NEAR(at.y - walker.pos.y, 4, 1e-4);
    CHECK_NEAR(at.z - walker.pos.z, 1, 1e-4);
    /* and it never sleeps */
    CHECK_INT(fixture->bodies.awake_count, 1);
}

TEST_F(BodiesFixture, an_impact_reports_its_speed_and_energy) {
    BodySpawn stone = fixture_stone(FALL_HEIGHT_M);
    BodyId id = bodies_add(&fixture->bodies, &stone);
    int32_t steps = 0;
    while (fixture->bodies.impact_count == 0 && steps++ < 2 * SIM_HZ) {
        fixture_run(fixture, 1);
    }
    const GroundImpact hit = fixture->bodies.impacts[0];
    const double restitution = SURFACE_HARD_SOIL.restitution, speed_mps = GRAVITY_MPS2;
    double lost_j =
        0.5 * (double)STONE_MASS_KG * speed_mps * speed_mps * (1 - restitution * restitution);
    /* one impact, this body */
    CHECK_INT(fixture->bodies.impact_count, 1);
    CHECK_INT(hit.body, id);
    CHECK_INT(hit.material, 0);
    /* at 9.81 m/s */
    CHECK_REL(hit.normal_speed_mps, speed_mps, EVENT_TOLERANCE);
    /* losing (1 - e^2) m v^2 / 2 */
    CHECK_REL(hit.energy_j, lost_j, EVENT_TOLERANCE);
    /* at the point of the ground under it */
    CHECK_NEAR(hit.pos.z, 0, 1e-3);
    CHECK_NEAR(hit.pos.x, FIXTURE_X_M, 1e-3);
    fixture_run(fixture, 1);
    /* and the list is cleared by the next step */
    CHECK_INT(fixture->bodies.impact_count, 0);
}

TEST_F(BodiesFixture, impacts_past_the_list_are_counted) {
    bodies_shutdown(&fixture->bodies);
    REQUIRE(bodies_init(&fixture->bodies, &(BodiesConfig){ CROWD, VACUUM_KGM3 }));
    BodySpawn stone = fixture_stone(1);
    for (int32_t i = 0; i < CROWD; i++) {
        bodies_add(&fixture->bodies, &stone);
    }
    for (int32_t i = 0; i < SIM_HZ && fixture->bodies.impact_count == 0; i++) {
        fixture_run(fixture, 1);
    }
    CHECK_INT(fixture->bodies.impact_count, BODIES_IMPACT_CAPACITY);
    CHECK_INT(fixture->bodies.dropped_impacts, CROWD - BODIES_IMPACT_CAPACITY);
}

TEST_F(BodiesFixture, random_abuse_leaves_every_body_finite_and_above_ground) {
    fixture_fill_with_air(fixture);
    fixture_hill(fixture);
    Rng rng;
    rng_seed(&rng, ABUSE_SEED);
    bool all_finite = true;
    float deepest_m = 0;
    for (int32_t step = 0; step < ABUSE_STEPS; step++) {
        BodySpawn stone = random_stone(&rng);
        BodyId victim = (BodyId)(rng_u32(&rng) % FIXTURE_CAPACITY);
        bool alive =
            victim < fixture->bodies.slot_end && (fixture->bodies.flags[victim] & BODY_ALIVE);
        if (step % 7 == 0) {
            bodies_add(&fixture->bodies, &stone);
        } else if (alive && step % 5 == 0) {
            bodies_remove(&fixture->bodies, victim);
        } else if (alive) {
            bodies_apply_impulse(&fixture->bodies, victim, stone.vel_mps);
        }
        fixture_run(fixture, 1);
        for (BodyId id = 0; id < fixture->bodies.slot_end; id++) {
            Vec3 at = bodies_pos_at(&fixture->bodies, id, 1);
            float sunk_m = terrain_height(&fixture->ground, at.x, at.y) -
                           (at.z - fixture->bodies.radius_m[id]);
            bool live = (fixture->bodies.flags[id] & BODY_ALIVE) != 0;
            all_finite = all_finite && (!live || isfinite(at.x + at.y + at.z));
            deepest_m = live ? fmaxf(deepest_m, sunk_m) : deepest_m;
        }
    }
    /* 3000 steps of random adds, removals and shoves: no NaN, no infinity */
    CHECK(all_finite);
    /* and nothing ends a step under the ground */
    CHECK(deepest_m < SUNK_TOLERANCE_M);
}

TEST_F(BodiesFixture, position_is_interpolated_between_steps) {
    BodySpawn stone = fixture_stone(10);
    stone.vel_mps = (Vec3){ 6, 0, 0 };
    BodyId id = bodies_add(&fixture->bodies, &stone);
    fixture_run(fixture, 1);
    float before_x = bodies_pos_at(&fixture->bodies, id, 0).x,
          after_x = bodies_pos_at(&fixture->bodies, id, 1).x;
    /* alpha 0 is the previous step, alpha 1 the present one */
    CHECK_NEAR(before_x, stone.pos.x, 0);
    CHECK_NEAR(after_x - before_x, 0.1, 1e-5);
    /* alpha 0.5 is half way */
    CHECK_NEAR(bodies_pos_at(&fixture->bodies, id, 0.5f).x - before_x, 0.05, 1e-5);
}

TEST_F(BodiesFixture, a_zero_length_step_changes_nothing) {
    fixture_fill_with_air(fixture);
    BodySpawn flying = fixture_stone(3), resting = fixture_stone(0);
    flying.vel_mps = (Vec3){ 2, -1, 4 };
    bodies_add(&fixture->bodies, &flying);
    bodies_add(&fixture->bodies, &resting);
    fixture_run(fixture, 3);
    uint32_t before = bodies_hash(&fixture->bodies);
    bodies_step(&fixture->bodies, &fixture->ground, &fixture->surface, 0);
    /* dt = 0 leaves a flying and a resting body as they were */
    CHECK(bodies_hash(&fixture->bodies) == before);
}

TEST_F(BodiesFixture, the_material_under_the_contact_sets_the_bounce) {
    const SurfaceProps materials[] = { ELASTIC_ICE, SURFACE_HARD_SOIL };
    const uint8_t west_ice_east_soil[] = { 0, 1 };
    SurfaceQuery map = { materials, west_ice_east_soil, 2, 1, 2.0f / FIXTURE_POSTS };
    BodySpawn west = fixture_stone(1), east = west;
    east.pos.x = FIXTURE_POSTS - FIXTURE_X_M;
    /* the map gives ice in the west half and soil in the east half */
    CHECK_INT(surface_material_at(&map, west.pos.x, west.pos.y), 0);
    CHECK_INT(surface_material_at(&map, east.pos.x, east.pos.y), 1);
    double fall_mps = sqrt(2 * (double)GRAVITY_MPS2 * 1);
    const double soil_restitution = SURFACE_HARD_SOIL.restitution;
    /* a stone comes back off the ice as fast as it hit */
    CHECK_REL(rebound_speed_mps(fixture, &map, west), fall_mps, EVENT_TOLERANCE);
    /* and off the soil at 0.3 of that */
    CHECK_REL(rebound_speed_mps(fixture, &map, east), soil_restitution * fall_mps, EVENT_TOLERANCE);
}

TEST_F(BodiesFixture, the_lesser_restitution_of_body_and_ground_wins) {
    fixture->props = ELASTIC_ICE;
    BodySpawn dull = fixture_stone(1);
    dull.restitution = 0.5f;
    double fall_mps = sqrt(2 * (double)GRAVITY_MPS2 * 1);
    /* a body of restitution 0.5 on a perfectly elastic floor rebounds at half speed */
    CHECK_REL(rebound_speed_mps(fixture, &fixture->surface, dull), 0.5 * fall_mps, EVENT_TOLERANCE);
}

/* stones thrown at the engine's hill in air, one shoved and one removed on the way */
static uint32_t hash_after_script(const Terrain *hill, uint32_t seed, Bodies *out_bodies) {
    SurfaceQuery soil = surface_uniform(&SURFACE_HARD_SOIL);
    if (!bodies_init(out_bodies, &(BodiesConfig){ FIXTURE_CAPACITY, AIR_DENSITY_KGM3 })) {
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
        bodies_step(out_bodies, hill, &soil, SIM_DT_S);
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
        bodies_step(&f->bodies, &f->ground, surface, SIM_DT_S);
    } while (f->bodies.impact_count == 0 && ++steps < 2 * SIM_HZ);
    /* the step ended a moment after the impact, a little higher and slower: v0^2 = v^2 + 2 g h */
    float risen_m = f->bodies.pos_z[id] - STONE_RADIUS_M, rising_mps = f->bodies.vel_z[id];
    float rebound_mps = sqrtf(rising_mps * rising_mps + 2 * GRAVITY_MPS2 * risen_m);
    bodies_remove(&f->bodies, id);
    return rebound_mps;
}

static bool hash_moved(const Bodies *bodies, uint32_t *last_hash) {
    uint32_t hash = bodies_hash(bodies);
    bool moved = hash != *last_hash;
    *last_hash = hash;
    return moved;
}
