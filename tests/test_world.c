#include "check.h"

#include <math.h>

#include "scene.h"
#include "world.h"

#define SEED 1
#define EPS_M 1e-3f
#define WALK_TOLERANCE_M 0.01f
#define FLAT_X_M 10.0f /* far from the hill: the ground is level here */
#define FLAT_Y_M 10.0f
#define HILL_X_M 64.0f
#define HILL_Y_M 64.0f
#define RADIUS_M 0.3f
#define HEIGHT_M 1.7f
#define DROP_M 5.0f
#define WALK_MPS 3.0f

static Entity *add_marker(World *world, Vec3 at);
static void step_times(World *world, int32_t steps);
static int32_t steps_to_fall(float height_m);

TEST(gravity_is_standard_gravity) {
    CHECK_NEAR(GRAVITY_MPS2, 9.81, 0.005);
}

TEST(dropped_entity_comes_to_rest_on_the_terrain) {
    World world;
    world_init(&world, SEED);
    Entity *marker = add_marker(&world, (Vec3){ FLAT_X_M, FLAT_Y_M, DROP_M });
    step_times(&world, 2 * SIM_HZ);
    CHECK(marker->grounded);
    CHECK_NEAR(marker->pos.z, terrain_height(&world.terrain, FLAT_X_M, FLAT_Y_M), EPS_M);
    CHECK_NEAR(marker->vel.z, 0.0, EPS_M);
}

/* v is updated before z each step, so z_k = h - g dt^2 k (k + 1) / 2: the entity lands on
 * the first step k where that reaches the ground */
TEST(drop_lands_on_the_step_the_integrator_predicts) {
    World world;
    world_init(&world, SEED);
    Entity *marker = add_marker(&world, (Vec3){ FLAT_X_M, FLAT_Y_M, DROP_M });
    int32_t landing_step = steps_to_fall(DROP_M);
    step_times(&world, landing_step - 1);
    CHECK(!marker->grounded);
    step_times(&world, 1);
    CHECK(marker->grounded);
    CHECK_NEAR(landing_step * SIM_DT_S, sqrtf(2 * DROP_M / GRAVITY_MPS2), 2 * SIM_DT_S);
}

TEST(one_second_at_3_mps_moves_3_m) {
    World world;
    world_init(&world, SEED);
    Entity *marker = add_marker(&world, (Vec3){ FLAT_X_M, FLAT_Y_M, 0 });
    entity_set_walk(marker, (Vec2){ 1, 0 }, WALK_MPS);
    step_times(&world, SIM_HZ);
    CHECK_NEAR(marker->pos.x, FLAT_X_M + WALK_MPS, WALK_TOLERANCE_M);
    CHECK_NEAR(marker->pos.y, FLAT_Y_M, EPS_M);
}

TEST(diagonal_walk_is_no_faster_than_the_speed) {
    Entity marker = { 0 };
    entity_set_walk(&marker, (Vec2){ 1, 1 }, WALK_MPS);
    CHECK_NEAR(hypotf(marker.vel.x, marker.vel.y), WALK_MPS, EPS_M);
}

TEST(half_pressed_direction_walks_at_half_speed) {
    Entity marker = { 0 };
    entity_set_walk(&marker, (Vec2){ 0.5f, 0 }, WALK_MPS);
    CHECK_NEAR(marker.vel.x, 0.5f * WALK_MPS, EPS_M);
}

/* with v updated before z, the apex is the sum of the rising steps:
 * dt (k v0 - g dt k (k + 1) / 2) for k = floor(v0 / (g dt)) */
TEST(jump_apex_matches_the_integrator_closed_form) {
    World world;
    world_init(&world, SEED);
    Entity *marker = add_marker(&world, (Vec3){ FLAT_X_M, FLAT_Y_M, 0 });
    step_times(&world, 1);
    float ground_m = marker->pos.z;
    entity_jump(marker);
    float top_m = ground_m;
    for (int32_t i = 0; i < SIM_HZ; i++) {
        world_step(&world, SIM_DT_S);
        top_m = fmaxf(top_m, marker->pos.z);
    }
    float rising_steps = floorf(JUMP_MPS / (GRAVITY_MPS2 * SIM_DT_S));
    float apex_m = SIM_DT_S * (rising_steps * JUMP_MPS -
                               GRAVITY_MPS2 * SIM_DT_S * rising_steps * (rising_steps + 1) / 2);
    CHECK_NEAR(top_m - ground_m, apex_m, EPS_M);
}

TEST(jump_is_ignored_in_the_air) {
    World world;
    world_init(&world, SEED);
    Entity *marker = add_marker(&world, (Vec3){ FLAT_X_M, FLAT_Y_M, 0 });
    step_times(&world, 1);
    entity_jump(marker);
    step_times(&world, 5);
    float rising_mps = marker->vel.z;
    entity_jump(marker);
    CHECK(!marker->grounded);
    CHECK_NEAR(marker->vel.z, rising_mps, 0.0);
}

TEST(jump_is_ignored_before_the_entity_has_landed) {
    World world;
    world_init(&world, SEED);
    Entity *marker = add_marker(&world, (Vec3){ FLAT_X_M, FLAT_Y_M, DROP_M });
    entity_jump(marker);
    CHECK_NEAR(marker->vel.z, 0.0, 0.0);
}

TEST(step_keeps_the_previous_position_for_interpolation) {
    World world;
    world_init(&world, SEED);
    Entity *marker = add_marker(&world, (Vec3){ FLAT_X_M, FLAT_Y_M, 0 });
    entity_set_walk(marker, (Vec2){ 1, 0 }, WALK_MPS);
    step_times(&world, 3);
    float before_x_m = marker->pos.x;
    step_times(&world, 1);
    CHECK_NEAR(marker->prev.x, before_x_m, 0.0);
    CHECK_NEAR(marker->pos.x - marker->prev.x, WALK_MPS * SIM_DT_S, 1e-5);
}

TEST(step_counter_advances_once_per_step) {
    World world;
    world_init(&world, SEED);
    step_times(&world, 7);
    CHECK_INT(world.step, 7);
}

TEST(walking_west_stops_at_the_west_edge) {
    World world;
    world_init(&world, SEED);
    Entity *marker = add_marker(&world, (Vec3){ 0.5f, FLAT_Y_M, 0 });
    entity_set_walk(marker, (Vec2){ -1, 0 }, WALK_MPS);
    step_times(&world, SIM_HZ);
    CHECK_NEAR(marker->pos.x, 0.0, 0.0);
}

TEST(walking_north_east_stops_at_the_last_terrain_post) {
    World world;
    world_init(&world, SEED);
    Entity *marker = add_marker(&world, (Vec3){ TERRAIN_W - 1.5f, TERRAIN_H - 1.5f, 0 });
    entity_set_walk(marker, (Vec2){ 1, 1 }, WALK_MPS);
    step_times(&world, SIM_HZ);
    CHECK_NEAR(marker->pos.x, TERRAIN_LAST_X, 0.0);
    CHECK_NEAR(marker->pos.y, TERRAIN_LAST_Y, 0.0);
    CHECK(marker->grounded);
}

TEST(full_entity_pool_refuses_one_more) {
    World world;
    world_init(&world, SEED);
    for (int32_t i = 0; i < MAX_ENTITIES; i++) {
        CHECK_INT(world_add_entity(&world, (Vec3){ FLAT_X_M, FLAT_Y_M, 0 }, RADIUS_M, HEIGHT_M), i);
    }
    CHECK_INT(world_add_entity(&world, (Vec3){ FLAT_X_M, FLAT_Y_M, 0 }, RADIUS_M, HEIGHT_M), -1);
    CHECK_INT(world.nents, MAX_ENTITIES);
}

TEST(hill_rises_over_two_metres_at_its_centre) {
    World world;
    world_init(&world, SEED);
    CHECK(terrain_height(&world.terrain, HILL_X_M, HILL_Y_M) > 2.0f);
}

TEST(ground_is_level_far_from_the_hill) {
    World world;
    world_init(&world, SEED);
    CHECK_NEAR(terrain_height(&world.terrain, FLAT_X_M, FLAT_Y_M), 0.0, EPS_M);
}

TEST(height_between_two_posts_is_their_mean) {
    World world;
    world_init(&world, SEED);
    const Terrain *terrain = &world.terrain;
    float west_m = terrain_height(terrain, 60.0f, 64.0f);
    float east_m = terrain_height(terrain, 61.0f, 64.0f);
    CHECK(fabsf(east_m - west_m) > 0.1f);
    CHECK_NEAR(terrain_height(terrain, 60.5f, 64.0f), (west_m + east_m) / 2, 1e-5);
}

TEST(height_outside_the_map_is_the_height_at_the_edge) {
    World world;
    world_init(&world, SEED);
    const Terrain *terrain = &world.terrain;
    CHECK_NEAR(terrain_height(terrain, -5.0f, HILL_Y_M), terrain_height(terrain, 0, HILL_Y_M), 0.0);
    CHECK_NEAR(terrain_height(terrain, TERRAIN_W + 5.0f, HILL_Y_M),
               terrain_height(terrain, TERRAIN_LAST_X, HILL_Y_M), 0.0);
    CHECK_NEAR(terrain_height(terrain, HILL_X_M, -5.0f), terrain_height(terrain, HILL_X_M, 0), 0.0);
    CHECK_NEAR(terrain_height(terrain, HILL_X_M, TERRAIN_H + 5.0f),
               terrain_height(terrain, HILL_X_M, TERRAIN_LAST_Y), 0.0);
}

/* the ground pass trusts these bounds: too tight and rows of ground go missing */
TEST(terrain_height_bounds_are_the_lowest_and_highest_post) {
    World world;
    world_init(&world, SEED);
    const Terrain *terrain = &world.terrain;
    float lowest_m = terrain->height[0], highest_m = terrain->height[0];
    for (int32_t i = 0; i < TERRAIN_W * TERRAIN_H; i++) {
        lowest_m = fminf(lowest_m, terrain->height[i]);
        highest_m = fmaxf(highest_m, terrain->height[i]);
    }
    CHECK_NEAR(terrain->min_height_m, lowest_m, 0.0);
    CHECK_NEAR(terrain->max_height_m, highest_m, 0.0);
}

TEST(checker_alternates_every_metre_in_both_axes) {
    CHECK(!terrain_checker_light(0.5f, 0.5f));
    CHECK(terrain_checker_light(1.5f, 0.5f));
    CHECK(terrain_checker_light(0.5f, 1.5f));
    CHECK(!terrain_checker_light(1.5f, 1.5f));
}

TEST(checker_keeps_alternating_across_zero) {
    CHECK(terrain_checker_light(-0.5f, 0.5f));
    CHECK(!terrain_checker_light(-0.5f, -0.5f));
}

static Entity *add_marker(World *world, Vec3 at) {
    int32_t index = world_add_entity(world, at, RADIUS_M, HEIGHT_M);
    return &world->ents[index];
}

static void step_times(World *world, int32_t steps) {
    for (int32_t i = 0; i < steps; i++) {
        world_step(world, SIM_DT_S);
    }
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
