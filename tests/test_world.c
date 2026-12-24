#include "check.h"

#include <math.h>
#include <stddef.h>
#include <string.h>

#include "clock.h"
#include "hash.h"
#include "physics_constants.h"
#include "world.h"

#define SEED 1
#define EPS_M 1e-3f
#define WALK_TOLERANCE_M 0.01f
#define POSTS_X 24
#define POSTS_Y 20
#define FLAT_X_M 10.0f
#define FLAT_Y_M 11.0f
#define HILL_HEIGHT_M 2.0f
#define HILL_RADIUS_M 3.0f
#define JUNK_BYTE 0xAB
#define RADIUS_M 0.3f
#define HEIGHT_M 1.7f
#define DROP_M 5.0f
#define WALK_MPS 3.0f
#define RUN_MPS 6.0f
#define LEDGE_X_M 8

static const Vec2 HILL_CENTRE_M = { 6, 9 };

typedef struct {
    Terrain terrain; /* flat until a test raises it */
    Colliders colliders;
    World world;
} Ground;

static void walk(Entity *e, Vec2 way, float speed_mps);
static bool ground_setup(Ground *fixture);
static void ground_teardown(Ground *fixture);
static Entity *add_marker(World *world, Vec3 at);
static void step_times(Ground *ground, int32_t steps);
static void stand(Ground *ground, Shape shape);
static float walk_with(Ground *ground, Entity *walker, Vec2 way, int32_t steps);
static void lay_uneven_beach(Terrain *terrain, uint32_t seed);
static bool is_well_on_map(const Entity *e);
static bool has_open_way(const Terrain *terrain, const Entity *e, Vec2 way);
static int32_t steps_to_fall(float height_m);
static bool hash_moved(const World *world, uint32_t *last_hash);
static void raise_west_of(Terrain *terrain, int32_t x_m, float height_m);

FIXTURE(Ground, ground_setup, ground_teardown)

TEST(gravity_is_standard_gravity) {
    CHECK_NEAR(GRAVITY_MPS2, 9.81, 0.005);
}

TEST_F(Ground, dropped_entity_comes_to_rest_on_the_terrain) {
    World *world = &fixture->world;
    Entity *marker = add_marker(world, (Vec3){ FLAT_X_M, FLAT_Y_M, DROP_M });
    step_times(fixture, 2 * SIM_HZ);
    CHECK(marker->grounded);
    CHECK_NEAR(marker->pos.z, terrain_height(&fixture->terrain, FLAT_X_M, FLAT_Y_M), EPS_M);
    CHECK_NEAR(marker->vel.z, 0.0, EPS_M);
}

TEST_F(Ground, entity_dropped_on_a_hill_rests_at_its_height) {
    terrain_add_hill(&fixture->terrain, HILL_CENTRE_M, HILL_HEIGHT_M, HILL_RADIUS_M);
    Entity *marker =
        add_marker(&fixture->world, (Vec3){ HILL_CENTRE_M.x, HILL_CENTRE_M.y, DROP_M });
    step_times(fixture, 2 * SIM_HZ);
    CHECK(marker->grounded);
    CHECK_NEAR(marker->pos.z, HILL_HEIGHT_M, EPS_M);
}

/* v is updated before z each step, so z_k = h - g dt^2 k (k + 1) / 2: the entity lands on
 * the first step k where that reaches the ground */
TEST_F(Ground, drop_lands_on_the_step_the_integrator_predicts) {
    World *world = &fixture->world;
    Entity *marker = add_marker(world, (Vec3){ FLAT_X_M, FLAT_Y_M, DROP_M });
    int32_t landing_step = steps_to_fall(DROP_M);
    step_times(fixture, landing_step - 1);
    CHECK(!marker->grounded);
    step_times(fixture, 1);
    CHECK(marker->grounded);
    CHECK_NEAR(landing_step * SIM_DT_S, sqrtf(2 * DROP_M / GRAVITY_MPS2), 2 * SIM_DT_S);
}

TEST_F(Ground, one_second_at_3_mps_moves_3_m) {
    World *world = &fixture->world;
    Entity *marker = add_marker(world, (Vec3){ FLAT_X_M, FLAT_Y_M, 0 });
    walk(marker, (Vec2){ 1, 0 }, WALK_MPS);
    step_times(fixture, SIM_HZ);
    CHECK_NEAR(marker->pos.x, FLAT_X_M + WALK_MPS, WALK_TOLERANCE_M);
    CHECK_NEAR(marker->pos.y, FLAT_Y_M, EPS_M);
}

/* with v updated before z, the apex is the sum of the rising steps:
 * dt (k v0 - g dt k (k + 1) / 2) for k = floor(v0 / (g dt)) */
TEST_F(Ground, jump_apex_matches_the_integrator_closed_form) {
    World *world = &fixture->world;
    Entity *marker = add_marker(world, (Vec3){ FLAT_X_M, FLAT_Y_M, 0 });
    step_times(fixture, 1);
    float ground_m = marker->pos.z;
    entity_jump(marker);
    float top_m = ground_m;
    for (int32_t i = 0; i < SIM_HZ; i++) {
        world_step(world, &fixture->terrain, &fixture->colliders, SIM_DT_S);
        top_m = fmaxf(top_m, marker->pos.z);
    }
    float rising_steps = floorf(JUMP_MPS / (GRAVITY_MPS2 * SIM_DT_S));
    float apex_m = SIM_DT_S * (rising_steps * JUMP_MPS -
                               GRAVITY_MPS2 * SIM_DT_S * rising_steps * (rising_steps + 1) / 2);
    CHECK_NEAR(top_m - ground_m, apex_m, EPS_M);
}

TEST_F(Ground, jump_is_ignored_in_the_air) {
    World *world = &fixture->world;
    Entity *marker = add_marker(world, (Vec3){ FLAT_X_M, FLAT_Y_M, 0 });
    step_times(fixture, 1);
    entity_jump(marker);
    step_times(fixture, 5);
    float rising_mps = marker->vel.z;
    entity_jump(marker);
    CHECK(!marker->grounded);
    CHECK_NEAR(marker->vel.z, rising_mps, 0.0);
}

TEST_F(Ground, jump_is_ignored_before_the_entity_has_landed) {
    World *world = &fixture->world;
    Entity *marker = add_marker(world, (Vec3){ FLAT_X_M, FLAT_Y_M, DROP_M });
    entity_jump(marker);
    CHECK_NEAR(marker->vel.z, 0.0, 0.0);
}

TEST_F(Ground, landing_allows_the_next_jump) {
    World *world = &fixture->world;
    Entity *marker = add_marker(world, (Vec3){ FLAT_X_M, FLAT_Y_M, 0 });
    step_times(fixture, 1);
    entity_jump(marker);
    step_times(fixture, SIM_HZ);
    entity_jump(marker);
    CHECK_NEAR(marker->vel.z, JUMP_MPS, 0.0);
}

/* a level ledge, then a drop: only the first step past the edge still follows the ground */
TEST_F(Ground, entity_that_runs_off_a_ledge_is_not_grounded_in_the_air) {
    World *world = &fixture->world;
    raise_west_of(&fixture->terrain, LEDGE_X_M, DROP_M);
    Entity *marker = add_marker(world, (Vec3){ LEDGE_X_M - 1, FLAT_Y_M, DROP_M });
    step_times(fixture, 1);
    CHECK(marker->grounded);
    walk(marker, (Vec2){ 1, 0 }, 10 * WALK_MPS);
    int32_t airborne_steps = 0, grounded_in_the_air = 0;
    for (int32_t i = 0; i < SIM_HZ / 4; i++) {
        world_step(world, &fixture->terrain, &fixture->colliders, SIM_DT_S);
        bool in_the_air =
            marker->pos.z > terrain_height(&fixture->terrain, marker->pos.x, FLAT_Y_M) + EPS_M;
        airborne_steps += in_the_air;
        grounded_in_the_air += in_the_air && marker->grounded;
    }
    CHECK(airborne_steps > 5);
    CHECK_INT(grounded_in_the_air, 0);
}

/* a tenth of a metre thick, and 60 m/s would take them a metre beyond it in one step */
TEST_F(Ground, nobody_is_thrown_through_a_wall) {
    stand(fixture, shape_wall((Vec3){ 12, FLAT_Y_M, 0 }, (Vec2){ 0.05f, 1 }, 3));
    stand(fixture, shape_wall((Vec3){ 11, FLAT_Y_M + 1, 0 }, (Vec2){ 1, 0.05f }, 3));
    const Vec2 WAYS[] = { { 1, 0 }, { 0, 1 } };
    for (int32_t i = 0; i < 2; i++) {
        Entity *thrown = add_marker(&fixture->world, (Vec3){ 11, FLAT_Y_M, 0 });
        for (int32_t k = 0; k < 20; k++) {
            walk(thrown, WAYS[i], 60);
            step_times(fixture, 1);
        }
        CHECK_NEAR(thrown->pos.x, i == 0 ? 11.95f - RADIUS_M : 11, EPS_M);
        CHECK_NEAR(thrown->pos.y, i == 0 ? FLAT_Y_M : FLAT_Y_M + 0.95f - RADIUS_M, EPS_M);
    }
}

/* 6 m/s down a slope of 0.5: the ground drops 5 cm a step, 36 times what gravity alone does */
TEST_F(Ground, running_downhill_stays_on_the_ground) {
    World *world = &fixture->world;
    for (int32_t i = 0; i < POSTS_X * POSTS_Y; i++) {
        fixture->terrain.height[i] = -0.5f * (float)(i % POSTS_X);
    }
    Entity *marker = add_marker(world, (Vec3){ 4, FLAT_Y_M, -2 });
    step_times(fixture, 1); /* lands */
    walk(marker, (Vec2){ 1, 0 }, 2 * WALK_MPS);
    int32_t grounded_steps = 0;
    for (int32_t i = 0; i < SIM_HZ; i++) {
        world_step(world, &fixture->terrain, &fixture->colliders, SIM_DT_S);
        grounded_steps += marker->grounded;
    }
    CHECK_INT(grounded_steps, SIM_HZ);
}

TEST_F(Ground, step_keeps_the_previous_position_for_interpolation) {
    World *world = &fixture->world;
    Entity *marker = add_marker(world, (Vec3){ FLAT_X_M, FLAT_Y_M, 0 });
    walk(marker, (Vec2){ 1, 0 }, WALK_MPS);
    step_times(fixture, 3);
    float before_x_m = marker->pos.x;
    step_times(fixture, 1);
    CHECK_NEAR(marker->prev.x, before_x_m, 0.0);
    CHECK_NEAR(marker->pos.x - marker->prev.x, WALK_MPS * SIM_DT_S, 1e-5);
}

TEST_F(Ground, step_counter_advances_once_per_step) {
    World *world = &fixture->world;
    step_times(fixture, 7);
    CHECK_INT(world->step, 7);
}

TEST_F(Ground, walking_west_stops_at_the_west_edge) {
    World *world = &fixture->world;
    Entity *marker = add_marker(world, (Vec3){ 0.5f, FLAT_Y_M, 0 });
    walk(marker, (Vec2){ -1, 0 }, WALK_MPS);
    step_times(fixture, SIM_HZ);
    CHECK_NEAR(marker->pos.x, 0.0, 0.0);
}

TEST_F(Ground, walking_north_east_stops_at_the_last_terrain_post) {
    World *world = &fixture->world;
    Entity *marker = add_marker(world, (Vec3){ POSTS_X - 1.5f, POSTS_Y - 1.5f, 0 });
    walk(marker, (Vec2){ 1, 1 }, WALK_MPS);
    step_times(fixture, SIM_HZ);
    CHECK_NEAR(marker->pos.x, POSTS_X - TERRAIN_EDGE_INSET_M, 0.0);
    CHECK_NEAR(marker->pos.y, POSTS_Y - TERRAIN_EDGE_INSET_M, 0.0);
    CHECK(marker->grounded);
}

TEST_F(Ground, edge_takes_only_the_speed_that_leads_off_the_map) {
    const float east_m = POSTS_X - TERRAIN_EDGE_INSET_M, north_m = POSTS_Y - TERRAIN_EDGE_INSET_M;
    Entity south_west = { .vel = { -3, -2, 1 } }, leaving = { .vel = { 3, 2, 1 } };
    Entity north_east = { .pos = { east_m, north_m, 0 }, .vel = { 3, 2, 1 } };
    Entity along_the_north = { .pos = { FLAT_X_M, north_m, 0 }, .vel = { -3, 2, 1 } };
    Entity *all[] = { &south_west, &leaving, &north_east, &along_the_north };
    const Vec3 left[] = { { 0, 0, 1 }, { 3, 2, 1 }, { 0, 0, 1 }, { -3, 0, 1 } };
    for (int32_t i = 0; i < 4; i++) {
        entity_stop_at_edge(all[i], &fixture->terrain);
        CHECK_NEAR(all[i]->vel.x, left[i].x, 0.0);
        CHECK_NEAR(all[i]->vel.y, left[i].y, 0.0);
        CHECK_NEAR(all[i]->vel.z, left[i].z, 0.0);
    }
}

TEST_F(Ground, full_entity_pool_refuses_one_more) {
    World *world = &fixture->world;
    for (int32_t i = 0; i < MAX_ENTITIES; i++) {
        CHECK_INT(world_add_entity(world, (Vec3){ FLAT_X_M, FLAT_Y_M, 0 }, RADIUS_M, HEIGHT_M), i);
    }
    CHECK_INT(world_add_entity(world, (Vec3){ FLAT_X_M, FLAT_Y_M, 0 }, RADIUS_M, HEIGHT_M), -1);
    CHECK_INT(world->nents, MAX_ENTITIES);
}

TEST_F(Ground, equal_worlds_stepped_alike_hash_alike) {
    World other;
    world_init(&other, SEED);
    add_marker(&other, (Vec3){ FLAT_X_M, FLAT_Y_M, DROP_M });
    add_marker(&fixture->world, (Vec3){ FLAT_X_M, FLAT_Y_M, DROP_M });
    for (int32_t i = 0; i < SIM_HZ; i++) {
        world_step(&other, &fixture->terrain, &fixture->colliders, SIM_DT_S);
    }
    step_times(fixture, SIM_HZ);
    CHECK_INT(world_hash(&other), world_hash(&fixture->world));
}

TEST_F(Ground, hash_sees_every_field_of_an_entity) {
    World *world = &fixture->world;
    Entity *marker = add_marker(world, (Vec3){ FLAT_X_M, FLAT_Y_M, 0 });
    uint32_t hash = world_hash(world);
    marker->pos.x = nextafterf(marker->pos.x, 0);
    CHECK(hash_moved(world, &hash));
    marker->prev.y = nextafterf(marker->prev.y, 0);
    CHECK(hash_moved(world, &hash));
    marker->vel.x = nextafterf(marker->vel.x, 1);
    CHECK(hash_moved(world, &hash));
    marker->radius_m += 0.1f;
    CHECK(hash_moved(world, &hash));
    marker->height_m += 0.1f;
    CHECK(hash_moved(world, &hash));
    marker->grounded = !marker->grounded;
    CHECK(hash_moved(world, &hash));
}

TEST_F(Ground, hash_sees_a_random_draw_an_added_entity_and_a_step) {
    World *world = &fixture->world;
    uint32_t hash = world_hash(world);
    rng_u32(&world->rng);
    CHECK(hash_moved(world, &hash));
    world_add_entity(world, (Vec3){ 0, 0, 0 }, 0, 0); /* all zero, like a free slot */
    CHECK(hash_moved(world, &hash));
    world->step++;
    CHECK(hash_moved(world, &hash));
}

TEST_F(Ground, a_walker_stops_at_a_post_straight_ahead) {
    stand(fixture, shape_post((Vec3){ 13, FLAT_Y_M, 0 }, 0.15f, 2));
    Entity *walker = add_marker(&fixture->world, (Vec3){ FLAT_X_M, FLAT_Y_M, 0 });
    CHECK(walk_with(fixture, walker, (Vec2){ 1, 0 }, 3 * SIM_HZ) > -EPS_M);
    CHECK_NEAR(walker->pos.x, 13 - 0.15f - RADIUS_M, EPS_M);
    CHECK_NEAR(walker->vel.x, 0, EPS_M);
}

/* a hand's breadth off its middle she slides round it and goes on east */
TEST_F(Ground, a_walker_slides_around_a_post_met_off_centre) {
    stand(fixture, shape_post((Vec3){ 13, FLAT_Y_M, 0 }, 0.15f, 2));
    Entity *walker = add_marker(&fixture->world, (Vec3){ FLAT_X_M, FLAT_Y_M + 0.1f, 0 });
    CHECK(walk_with(fixture, walker, (Vec2){ 1, 0 }, 3 * SIM_HZ) > -EPS_M);
    CHECK(walker->pos.x > 14);
    CHECK_NEAR(walker->pos.y, FLAT_Y_M + 0.15f + RADIUS_M, 0.01);
}

/* at 45 degrees into it: half of the speed squared stays, along the wall */
TEST_F(Ground, a_walker_slides_along_a_wall) {
    stand(fixture, shape_wall((Vec3){ 12, 14, 0 }, (Vec2){ 8, 0.1f }, 2));
    Entity *walker = add_marker(&fixture->world, (Vec3){ 6, 13.9f - RADIUS_M, 0 });
    CHECK(walk_with(fixture, walker, (Vec2){ 1, 1 }, SIM_HZ) > -EPS_M);
    CHECK_NEAR(walker->pos.x, 6 + WALK_MPS / sqrtf(2), WALK_TOLERANCE_M);
    CHECK_NEAR(walker->pos.y, 13.9f - RADIUS_M, EPS_M);
    CHECK_NEAR(walker->vel.x, WALK_MPS / sqrtf(2), EPS_M);
    CHECK_NEAR(walker->vel.y, 0, EPS_M);
}

TEST_F(Ground, a_walker_does_not_fit_between_two_close_posts) {
    stand(fixture, shape_post((Vec3){ 13, FLAT_Y_M + 0.4f, 0 }, 0.15f, 2));
    stand(fixture, shape_post((Vec3){ 13, FLAT_Y_M - 0.4f, 0 }, 0.15f, 2)); /* 0.5 m free */
    Entity *walker = add_marker(&fixture->world, (Vec3){ FLAT_X_M, FLAT_Y_M, 0 });
    CHECK(walk_with(fixture, walker, (Vec2){ 1, 0 }, 3 * SIM_HZ) > -0.01f);
    CHECK(walker->pos.x < 13);
}

/* Two stems 0.5 m apart, met from every side while she runs: the way out of the one leads into the
 * other and back. She may stand in front of them, but not in either, and never jumps. */
TEST_F(Ground, a_runner_caught_between_two_stems_is_in_neither) {
    const Shape stems[] = { shape_post((Vec3){ 12, FLAT_Y_M, 0 }, 0.1f, 2),
                            shape_post((Vec3){ 12, FLAT_Y_M + 0.5f, 0 }, 0.05f, 2) };
    stand(fixture, stems[0]);
    stand(fixture, stems[1]);
    float deepest_m = 0, farthest_m = 0;
    for (int32_t i = 0; i < 360; i++) {
        float angle = TAU_F * (float)i / 72, aside_m = 0.1f * (float)(i / 72 - 2);
        const Vec2 way = { cosf(angle), sinf(angle) };
        const Vec3 start = { 12 - 2 * way.x - aside_m * way.y,
                             FLAT_Y_M + 0.25f - 2 * way.y + aside_m * way.x, 0 };
        fixture->world.nents = 0;
        Entity *runner = add_marker(&fixture->world, start);
        for (int32_t k = 0; k < SIM_HZ; k++) {
            walk(runner, way, RUN_MPS);
            step_times(fixture, 1);
            for (int32_t n = 0; n < 2; n++) {
                ShapeGap at =
                    shape_footprint_gap(&stems[n], (Vec2){ runner->pos.x, runner->pos.y });
                deepest_m = fmaxf(deepest_m, RADIUS_M - at.gap_m);
            }
            farthest_m = fmaxf(
                farthest_m, hypotf(runner->pos.x - runner->prev.x, runner->pos.y - runner->prev.y));
        }
    }
    CHECK(deepest_m < EPS_M);
    CHECK(farthest_m <= RUN_MPS * SIM_DT_S + EPS_M);
}

/* 0.5 m wide and she is 0.6: no push to one side ever frees her, so she must not get in */
TEST_F(Ground, a_walker_does_not_enter_a_passage_too_narrow_for_her) {
    stand(fixture, shape_wall((Vec3){ 14, FLAT_Y_M + 0.35f, 0 }, (Vec2){ 2, 0.1f }, 2));
    stand(fixture, shape_wall((Vec3){ 14, FLAT_Y_M - 0.35f, 0 }, (Vec2){ 2, 0.1f }, 2));
    Entity *walker = add_marker(&fixture->world, (Vec3){ FLAT_X_M, FLAT_Y_M + 0.01f, 0 });
    CHECK(walk_with(fixture, walker, (Vec2){ 1, 0 }, 3 * SIM_HZ) > -0.01f);
    CHECK(walker->pos.x < 12.1f);
}

/* a jump of 0.8 m clears a block of 0.5 m; on foot she cannot, and under a beam she can */
TEST_F(Ground, a_jumper_lands_on_a_low_block_and_walks_off_it) {
    stand(fixture, shape_wall((Vec3){ 12, FLAT_Y_M, 0 }, (Vec2){ 0.5f, 0.5f }, 0.5f));
    stand(fixture, shape_wall((Vec3){ 14, FLAT_Y_M, 1.8f }, (Vec2){ 0.1f, 2 }, 0.2f));
    Entity *walker = add_marker(&fixture->world, (Vec3){ 11, FLAT_Y_M, 0 });
    step_times(fixture, 1);
    walk_with(fixture, walker, (Vec2){ 1, 0 }, SIM_HZ);
    CHECK_NEAR(walker->pos.x, 11.5f - RADIUS_M, EPS_M);
    entity_jump(walker);
    walk_with(fixture, walker, (Vec2){ 0.7f, 0 }, 50);
    CHECK(walker->grounded);
    CHECK_NEAR(walker->pos.z, 0.5, EPS_M);
    walk_with(fixture, walker, (Vec2){ 1, 0 }, 2 * SIM_HZ);
    CHECK_NEAR(walker->pos.z, 0, EPS_M);
    CHECK(walker->pos.x > 15);
}

/* Up a block of 0.4 m at 0.5 m/s: she rises from 0.14 m before its edge, not at once and not faster
 * than she climbs, and comes down behind it in the same time. What is higher than 0.45 m, or as
 * thin as a stake, stops her. */
TEST_F(Ground, a_climber_walks_over_what_is_no_higher_than_her_step) {
    static const struct {
        Shape shape;
        bool is_step;
    } THINGS[] = {
        { { { 12, FLAT_Y_M }, { 0.5f, 0.5f }, 0, 0, 0.40f, false }, true },
        { { { 12, FLAT_Y_M }, { 0.5f, 0.5f }, 0, 0, 0.44f, false }, true },
        { { { 12, FLAT_Y_M }, { 0.5f, 0.5f }, 0, 0, 0.46f, false }, false },
        { { { 12, FLAT_Y_M }, { 0, 0 }, 0.05f, 0, 0.40f, false }, false },
        { { { 12, FLAT_Y_M }, { 0, 0 }, 0.30f, 0, 0.10f, true }, false },
    };
    for (size_t i = 0; i < sizeof THINGS / sizeof THINGS[0]; i++) {
        Colliders one;
        REQUIRE(colliders_init(&one, 2));
        CHECK(colliders_add(&one, &THINGS[i].shape, &SURFACE_WOOD) != COLLIDER_NONE);
        Entity e = { .pos = { 11, FLAT_Y_M, 0 },
                     .radius_m = RADIUS_M,
                     .height_m = HEIGHT_M,
                     .step_m = 0.45f,
                     .climb_mps = 0.5f,
                     .grounded = true };
        float highest_m = 0, fastest_mps = 0, farthest_m = 0;
        for (int32_t k = 0; k < 4 * SIM_HZ; k++) {
            walk(&e, (Vec2){ 1, 0 }, 0.5f);
            entity_step(&e, &(EntitySurroundings){ &fixture->terrain, &one }, SIM_DT_S);
            highest_m = fmaxf(highest_m, e.pos.z);
            fastest_mps = fmaxf(fastest_mps, fabsf(e.pos.z - e.prev.z) * SIM_HZ);
            farthest_m = fmaxf(farthest_m, e.pos.x);
            CHECK(e.grounded);
        }
        if (THINGS[i].is_step) {
            CHECK_NEAR(highest_m, THINGS[i].shape.z1, EPS_M);
            CHECK_NEAR(fastest_mps, 0.5, 1e-3);
            CHECK_NEAR(farthest_m, 13, 0.01); /* nothing held her */
        } else {
            CHECK(farthest_m < 12);
        }
        colliders_shutdown(&one);
    }
}

/* half way up a step she jumps as high as from the ground, and lands on the step */
TEST_F(Ground, a_climber_jumps_off_half_way_up_a_step) {
    stand(fixture, shape_wall((Vec3){ 12, FLAT_Y_M, 0 }, (Vec2){ 0.5f, 0.5f }, 0.4f));
    Entity *e = add_marker(&fixture->world, (Vec3){ 11.4f, FLAT_Y_M, 0 });
    e->step_m = 0.45f;
    e->climb_mps = 0.5f;
    e->grounded = true;
    step_times(fixture, SIM_HZ * 2 / 5);
    CHECK_NEAR(e->pos.z, 0.5 * (0.4 - 0.1 / 2), 0.01); /* up to speed in 0.1 s */
    entity_jump(e);
    step_times(fixture, 1);
    CHECK(!e->grounded);
    float top_m = 0;
    for (int32_t i = 0; i < 2 * SIM_HZ; i++) {
        step_times(fixture, 1);
        top_m = fmaxf(top_m, e->pos.z);
    }
    CHECK_NEAR(top_m, 0.175 + (double)(JUMP_MPS * JUMP_MPS / (2 * GRAVITY_MPS2)), 0.04);
    CHECK_NEAR(e->pos.z, 0.4, EPS_M);
}

/* A roof of 6 m x 4 m at 2 m, and she is 1.7: jumping on the spot, and walking in with a jump, she
 * bumps her head and is not moved aside. In no step does she go farther than she walks. */
TEST_F(Ground, a_jump_under_a_roof_ends_at_the_roof) {
    stand(fixture, shape_wall((Vec3){ 13, FLAT_Y_M, 2 }, (Vec2){ 3, 2 }, 0.2f));
    for (int32_t i = 0; i < 40; i++) {
        float start_x = i == 0 ? 13 : 8.5f + 0.03f * (float)i;
        Entity *walker = add_marker(&fixture->world, (Vec3){ start_x, FLAT_Y_M + 0.3f, 0 });
        float highest_m = 0, farthest_m = 0;
        for (int32_t k = 0; k < SIM_HZ; k++) {
            walk(walker, (Vec2){ i == 0 ? 0 : 1, 0 }, WALK_MPS);
            if (k % 20 == 5) {
                entity_jump(walker);
            }
            step_times(fixture, 1);
            bool is_under = walker->pos.x > 10 + RADIUS_M;
            highest_m = is_under ? fmaxf(highest_m, walker->pos.z) : highest_m;
            farthest_m = fmaxf(farthest_m, fabsf(walker->pos.x - walker->prev.x));
            farthest_m = fmaxf(farthest_m, fabsf(walker->pos.y - walker->prev.y));
        }
        CHECK(highest_m <= 2 - HEIGHT_M + EPS_M);
        CHECK(farthest_m <= WALK_MPS * SIM_DT_S + EPS_M);
        CHECK(i > 0 || highest_m > 0.29f);
        fixture->world.nents = 0;
    }
}

/* the ground rises one in four under a level roof: she stops where there is no room for her head */
TEST_F(Ground, a_walker_stops_where_the_ground_rises_to_the_roof) {
    for (int32_t i = 0; i < POSTS_X * POSTS_Y; i++) {
        fixture->terrain.height[i] = 0.25f * (float)(i % POSTS_X);
    }
    stand(fixture, shape_wall((Vec3){ 13, FLAT_Y_M, 5 }, (Vec2){ 6, 2 }, 0.2f));
    Entity *walker = add_marker(&fixture->world, (Vec3){ 8, FLAT_Y_M, 2 });
    for (int32_t i = 0; i < 4 * SIM_HZ; i++) {
        walk(walker, (Vec2){ 1, 0 }, WALK_MPS);
        step_times(fixture, 1);
        CHECK(fabsf(walker->pos.x - walker->prev.x) <= WALK_MPS * SIM_DT_S + EPS_M);
    }
    CHECK_NEAR(walker->pos.x, (5 - HEIGHT_M) / 0.25f, WALK_MPS * SIM_DT_S + EPS_M);
}

/* a post 0.4 m from the edge of the map: the way round it on that side leads off the map */
TEST_F(Ground, the_way_around_a_post_does_not_lead_off_the_map) {
    stand(fixture, shape_post((Vec3){ 0.4f, FLAT_Y_M, 0 }, 0.15f, 2));
    Entity *walker = add_marker(&fixture->world, (Vec3){ 0.2f, FLAT_Y_M - 2, 0 });
    for (int32_t i = 0; i < 3 * SIM_HZ; i++) {
        walk(walker, (Vec2){ -0.2f, 1 }, WALK_MPS);
        step_times(fixture, 1);
        CHECK(walker->pos.x >= 0);
    }
}

/* a post grows where she stands: she comes out of it at once, standing or walking */
TEST_F(Ground, a_walker_leaves_what_was_put_on_her) {
    Entity *walker = add_marker(&fixture->world, (Vec3){ 13.1f, FLAT_Y_M, 0 });
    stand(fixture, shape_post((Vec3){ 13, FLAT_Y_M, 0 }, 0.2f, 2));
    step_times(fixture, 1);
    CHECK_NEAR(walker->pos.x, 13 + 0.2f + RADIUS_M, EPS_M);
}

/* Five uneven beds that fall to the east by 0.25 m per metre, give or take half of that from post
 * to post: north and south along the line of 1.1 m of water, and 10 and 30 degrees out of it, at a
 * walk and a run. She may stand only where no way within 75 degrees of hers is open, she is never
 * deeper than she wades, and never goes farther in a step than she walks. */
TEST_F(Ground, a_walk_along_deep_water_does_not_end_before_the_shore_does) {
    const float outwards_deg[] = { 0, 10, 30 }, speeds_mps[] = { WALK_MPS, RUN_MPS };
    int32_t walks = 0, stops = 0;
    float deepest_m = 0, farthest = 0;
    for (uint32_t seed = 1; seed <= 5; seed++) {
        lay_uneven_beach(&fixture->terrain, seed);
        for (int32_t i = 0; i < 2 * 3 * 2 * 6; i++) {
            const float side = i % 2 ? 1 : -1, speed_mps = speeds_mps[i / 6 % 2];
            const float angle = outwards_deg[i / 2 % 3] * PI_F / 180;
            const Vec2 way = { sinf(angle), side * cosf(angle) };
            const float start_y = side > 0 ? 2 + (float)(i / 12) : 17 - (float)(i / 12);
            fixture->world.nents = 0;
            Entity *walker = add_marker(&fixture->world, (Vec3){ 9, start_y, 0 });
            while (is_well_on_map(walker)) {
                walk(walker, way, speed_mps);
                step_times(fixture, 1);
                const float went_m =
                    hypotf(walker->pos.x - walker->prev.x, walker->pos.y - walker->prev.y);
                const float bed_m = terrain_height(&fixture->terrain, walker->pos.x, walker->pos.y);
                deepest_m = fmaxf(deepest_m, -bed_m - ENTITY_WADE_DEPTH_M);
                farthest = fmaxf(farthest, went_m / (speed_mps * SIM_DT_S));
                if (went_m < 0.02f * speed_mps * SIM_DT_S) {
                    stops += has_open_way(&fixture->terrain, walker, way);
                    break;
                }
            }
            walks++;
        }
    }
    CHECK_INT(walks, 360);
    CHECK_INT(stops, 0);
    CHECK(deepest_m < 0.015f);
    CHECK_NEAR(farthest, 1, 4e-3); /* 0.1 % and 0.1 mm of 50 */
}

/* an animal is no entity of the World: it keeps its own and steps it */
TEST_F(Ground, an_entity_of_ones_own_walks_around_posts_too) {
    stand(fixture, shape_post((Vec3){ 13, FLAT_Y_M, 0 }, 0.15f, 2));
    const Vec3 start = { FLAT_X_M, FLAT_Y_M + 0.1f, 0 };
    Entity deer = { .pos = start, .prev = start, .radius_m = 0.25f, .height_m = 0.9f };
    const EntitySurroundings around = { &fixture->terrain, &fixture->colliders };
    float nearest_m = INFINITY;
    for (int32_t i = 0; i < 2 * SIM_HZ; i++) {
        walk(&deer, (Vec2){ 1, 0 }, WALK_MPS);
        entity_step(&deer, &around, SIM_DT_S);
        nearest_m = fminf(nearest_m, hypotf(deer.pos.x - 13, deer.pos.y - FLAT_Y_M) - 0.4f);
    }
    CHECK_NEAR(nearest_m, 0, EPS_M);
    CHECK(deer.pos.x > 15);
    CHECK(deer.grounded);
}

TEST_F(Ground, hash_ignores_padding_and_unused_slots) {
    World *dirty = &fixture->world, clean;
    world_init(&clean, SEED);
    add_marker(&clean, (Vec3){ 1, 2, 3 });
    add_marker(dirty, (Vec3){ 1, 2, 3 });
    size_t fields_end = offsetof(Entity, grounded) + sizeof dirty->ents[0].grounded;
    memset((uint8_t *)&dirty->ents[0] + fields_end, JUNK_BYTE, sizeof(Entity) - fields_end);
    memset(&dirty->ents[1], JUNK_BYTE, sizeof dirty->ents - sizeof dirty->ents[0]);
    CHECK_INT(world_hash(&clean), world_hash(dirty));
}

static bool ground_setup(Ground *fixture) {
    if (!terrain_init(&fixture->terrain, POSTS_X, POSTS_Y) ||
        !colliders_init(&fixture->colliders, 8)) {
        return false;
    }
    world_init(&fixture->world, SEED);
    return true;
}

static void ground_teardown(Ground *fixture) {
    colliders_shutdown(&fixture->colliders);
    terrain_shutdown(&fixture->terrain);
}

static Entity *add_marker(World *world, Vec3 at) {
    int32_t index = world_add_entity(world, at, RADIUS_M, HEIGHT_M);
    return &world->ents[index];
}

static void step_times(Ground *ground, int32_t steps) {
    for (int32_t i = 0; i < steps; i++) {
        world_step(&ground->world, &ground->terrain, &ground->colliders, SIM_DT_S);
    }
}

static void stand(Ground *ground, Shape shape) {
    CHECK(colliders_add(&ground->colliders, &shape, &SURFACE_WOOD) != COLLIDER_NONE);
}

/* the way the sim walks her: the velocity is set anew every step. Returns the smallest gap to
 * collider 0 on the way. */
static float walk_with(Ground *ground, Entity *walker, Vec2 way, int32_t steps) {
    float nearest_m = INFINITY;
    for (int32_t i = 0; i < steps; i++) {
        walk(walker, way, WALK_MPS);
        step_times(ground, 1);
        const Shape *s = &ground->colliders.items[0].shape;
        ShapeGap at = shape_footprint_gap(s, (Vec2){ walker->pos.x, walker->pos.y });
        nearest_m = fminf(nearest_m, at.gap_m - walker->radius_m);
    }
    return nearest_m;
}

/* the sea begins at about x = 5, and is 1.1 m deep at about x = 9.4 */
static void lay_uneven_beach(Terrain *terrain, uint32_t seed) {
    for (int32_t i = 0; i < POSTS_X * POSTS_Y; i++) {
        const int32_t x = i % POSTS_X, y = i / POSTS_X;
        const float uneven_m = 0.125f * (2 * hash_unit(x, y, seed) - 1);
        terrain->height[i] = 0.25f * (5 - (float)x) + uneven_m;
    }
    terrain->sea_level_m = 0;
}

static bool is_well_on_map(const Entity *e) {
    return e->pos.x > 1 && e->pos.x < POSTS_X - 2 && e->pos.y > 1 && e->pos.y < POSTS_Y - 2;
}

/* 2 and 10 cm on, at most 75 degrees off her way, the water is no deeper than she wades */
static bool has_open_way(const Terrain *terrain, const Entity *e, Vec2 way) {
    for (int32_t off_deg = -75; off_deg <= 75; off_deg += 5) {
        const Vec2 to = vec2_rot(way, (float)off_deg * PI_F / 180);
        const float near_m =
            terrain_height(terrain, e->pos.x + 0.02f * to.x, e->pos.y + 0.02f * to.y);
        const float far_m = terrain_height(terrain, e->pos.x + 0.1f * to.x, e->pos.y + 0.1f * to.y);
        if (fminf(near_m, far_m) >= -ENTITY_WADE_DEPTH_M) {
            return true;
        }
    }
    return false;
}

static int32_t steps_to_fall(float height_m) {
    float fallen_m = 0;
    int32_t steps = 0;
    while (fallen_m < height_m) {
        steps++;
        fallen_m += GRAVITY_MPS2 * SIM_DT_S * SIM_DT_S * (float)steps;
    }
    return steps;
}

/* sideways at that speed from now on, whatever it does up and down */
static void walk(Entity *e, Vec2 way, float speed_mps) {
    const Vec2 vel = vec2_scale(way, speed_mps / fmaxf(vec2_len(way), 1));
    e->vel.x = vel.x;
    e->vel.y = vel.y;
}

static bool hash_moved(const World *world, uint32_t *last_hash) {
    uint32_t hash = world_hash(world);
    bool moved = hash != *last_hash;
    *last_hash = hash;
    return moved;
}

static void raise_west_of(Terrain *terrain, int32_t x_m, float height_m) {
    for (int32_t i = 0; i < POSTS_X * POSTS_Y; i++) {
        terrain->height[i] = i % POSTS_X <= x_m ? height_m : 0;
    }
}
