#include "check.h"

#include <math.h>
#include <stddef.h>

#include "rng.h"
#include "terrain.h"

#define POSTS_X 17
#define POSTS_Y 14
#define EPS_M 1e-4
#define EDGE_TOLERANCE_M (2 * (TERRAIN_EDGE_INSET_M - 1)) /* the inset, on a slope of 1 */
#define HILL_HEIGHT_M 2.5f
#define HILL_RADIUS_M 3.0f

static const Vec2 HILL_CENTRE_M = { 6, 9 }; /* x and y differ: a swapped axis shows */

typedef struct {
    Terrain terrain;
} Ground;

static bool ground_setup(Ground *fixture);
static void ground_teardown(Ground *fixture);
static void raise_hill(Terrain *terrain);
static void shape_twisted_plane(Terrain *terrain);

FIXTURE(Ground, ground_setup, ground_teardown)

TEST_F(Ground, new_terrain_is_flat_at_the_asked_size) {
    const Terrain *terrain = &fixture->terrain;
    CHECK_INT(terrain->posts_x, POSTS_X);
    CHECK_INT(terrain->posts_y, POSTS_Y);
    int32_t raised = 0;
    for (int32_t i = 0; i < POSTS_X * POSTS_Y; i++) {
        raised += terrain->height[i] != 0;
    }
    CHECK_INT(raised, 0);
}

/* the refusals are printed on stderr: those two lines in the test output are expected */
TEST(init_refuses_fewer_than_two_posts_and_holds_nothing) {
    Terrain terrain;
    CHECK(!terrain_init(&terrain, 1, 8));
    CHECK(terrain.height == NULL);
    terrain_shutdown(&terrain);
    CHECK(!terrain_init(&terrain, 8, 1));
    CHECK(terrain.height == NULL);
    terrain_shutdown(&terrain);
}

TEST(two_posts_per_axis_is_the_smallest_terrain) {
    Terrain terrain;
    CHECK(terrain_init(&terrain, TERRAIN_MIN_POSTS, TERRAIN_MIN_POSTS));
    terrain_shutdown(&terrain);
}

#ifndef __SANITIZE_ADDRESS__ /* there an impossible size ends the process instead */
/* 2^64 bytes; prints one line on stderr */
TEST(init_without_memory_fails_and_holds_nothing) {
    Terrain terrain;
    CHECK(!terrain_init(&terrain, INT32_MAX, INT32_MAX));
    CHECK(terrain.height == NULL);
    CHECK_INT(terrain.posts_x, 0);
    terrain_shutdown(&terrain);
}
#endif

TEST_F(Ground, height_is_bilinear_between_posts) {
    Terrain *terrain = &fixture->terrain;
    terrain->height[1 + 0 * POSTS_X] = 1;
    terrain->height[0 + 1 * POSTS_X] = 2;
    terrain->height[1 + 1 * POSTS_X] = 3;
    CHECK_NEAR(terrain_height(terrain, 1, 1), 3.0, 0.0);
    CHECK_NEAR(terrain_height(terrain, 0.25f, 0), 0.25, EPS_M);
    CHECK_NEAR(terrain_height(terrain, 0, 0.5f), 1.0, EPS_M);
    CHECK_NEAR(terrain_height(terrain, 0.5f, 0.5f), 1.5, EPS_M);
}

TEST_F(Ground, height_between_two_posts_on_a_hill_is_their_mean) {
    const Terrain *terrain = &fixture->terrain;
    raise_hill(&fixture->terrain);
    float west_m = terrain_height(terrain, 3, 9);
    float east_m = terrain_height(terrain, 4, 9);
    CHECK(east_m - west_m > 0.1f);
    CHECK_NEAR(terrain_height(terrain, 3.5f, 9), (west_m + east_m) / 2, 1e-5);
}

/* height = x + 100 y: every post differs from its neighbours, and the rows are not square */
TEST_F(Ground, height_outside_the_ground_is_the_height_at_the_edge) {
    Terrain *terrain = &fixture->terrain;
    for (int32_t i = 0; i < POSTS_X * POSTS_Y; i++) {
        terrain->height[i] = (float)(i % POSTS_X) + 100 * (float)(i / POSTS_X);
    }
    CHECK_NEAR(terrain_height(terrain, -50, 1), 100.0, 0.0);
    CHECK_NEAR(terrain_height(terrain, 2, -7), 2.0, 0.0);
    CHECK_NEAR(terrain_height(terrain, 1e9f, 1), 100 + (POSTS_X - 1), EDGE_TOLERANCE_M);
    CHECK_NEAR(terrain_height(terrain, 2, 99), 2 + 100 * (POSTS_Y - 1), 100 * EDGE_TOLERANCE_M);
    CHECK_NEAR(terrain_height(terrain, 1e9f, 1), terrain_height(terrain, terrain->last_x_m, 1),
               0.0);
    CHECK_NEAR(terrain_height(terrain, 2, 99), terrain_height(terrain, 2, terrain->last_y_m), 0.0);
}

/* an unclamped NaN would index far outside the posts */
TEST_F(Ground, height_at_a_nan_coordinate_is_the_height_at_zero) {
    raise_hill(&fixture->terrain);
    const Terrain *terrain = &fixture->terrain;
    CHECK_NEAR(terrain_height(terrain, NAN, 9), terrain_height(terrain, 0, 9), 0.0);
    CHECK_NEAR(terrain_height(terrain, 6, NAN), terrain_height(terrain, 6, 0), 0.0);
}

TEST_F(Ground, rows_are_posts_x_apart_on_a_non_square_terrain) {
    Terrain *terrain = &fixture->terrain;
    for (int32_t y = 0; y < POSTS_Y; y++) {
        for (int32_t x = 0; x < POSTS_X; x++) {
            terrain->height[x + y * POSTS_X] = (float)(x + 10 * y);
        }
    }
    CHECK_NEAR(terrain_height(terrain, 3, 1), 13.0, 0.0);
    CHECK_NEAR(terrain_height(terrain, 2.5f, 0.5f), 7.5, EPS_M);
}

TEST_F(Ground, hill_peaks_at_its_centre_and_falls_off) {
    const Terrain *terrain = &fixture->terrain;
    const float x = HILL_CENTRE_M.x, y = HILL_CENTRE_M.y;
    float one_radius_out_m = HILL_HEIGHT_M * expf(-0.5f);
    raise_hill(&fixture->terrain);
    CHECK_NEAR(terrain_height(terrain, x, y), HILL_HEIGHT_M, EPS_M);
    CHECK_NEAR(terrain_height(terrain, x + HILL_RADIUS_M, y), one_radius_out_m, EPS_M);
    CHECK_NEAR(terrain_height(terrain, x, y - HILL_RADIUS_M), one_radius_out_m, EPS_M);
    CHECK_NEAR(terrain_height(terrain, 16, 0), 0.0, 0.01);
}

TEST_F(Ground, second_hill_adds_to_the_first) {
    raise_hill(&fixture->terrain);
    raise_hill(&fixture->terrain);
    CHECK_NEAR(terrain_height(&fixture->terrain, HILL_CENTRE_M.x, HILL_CENTRE_M.y),
               2 * HILL_HEIGHT_M, EPS_M);
}

/* the views size their ground pass by these bounds: too tight and rows of ground go missing */
TEST_F(Ground, height_bounds_are_the_lowest_and_the_highest_post) {
    Terrain *terrain = &fixture->terrain;
    CHECK_NEAR(terrain->min_height_m, 0.0, 0.0);
    CHECK_NEAR(terrain->max_height_m, 0.0, 0.0);
    raise_hill(terrain);
    CHECK_NEAR(terrain->min_height_m, terrain_height(terrain, 16, 0), 0.01);
    CHECK_NEAR(terrain->max_height_m, HILL_HEIGHT_M, EPS_M);
    raise_hill(terrain);
    CHECK_NEAR(terrain->max_height_m, 2 * HILL_HEIGHT_M, EPS_M);
    terrain_add_hill(terrain, (Vec2){ 14, 2 }, -4, 1); /* a pit */
    CHECK_NEAR(terrain->min_height_m, -4.0, 0.01);
    CHECK_NEAR(terrain->max_height_m, 2 * HILL_HEIGHT_M, EPS_M);
}

TEST_F(Ground, height_bounds_see_the_first_and_the_last_post) {
    Terrain *terrain = &fixture->terrain;
    terrain->height[0] = -3;
    terrain->height[POSTS_X * POSTS_Y - 1] = 7;
    terrain_update_height_bounds(terrain);
    CHECK_NEAR(terrain->min_height_m, -3.0, 0.0);
    CHECK_NEAR(terrain->max_height_m, 7.0, 0.0);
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

TEST_F(Ground, hash_is_equal_for_equal_terrains_and_sees_the_last_post) {
    Terrain same;
    if (CHECK(terrain_init(&same, POSTS_X, POSTS_Y))) {
        CHECK_INT(terrain_hash(&same), terrain_hash(&fixture->terrain));
        same.height[POSTS_X * POSTS_Y - 1] = nextafterf(0, 1);
        terrain_update_height_bounds(&same);
        CHECK(terrain_hash(&same) != terrain_hash(&fixture->terrain));
    }
    terrain_shutdown(&same);
}

TEST_F(Ground, hash_sees_the_sea_level) {
    uint32_t dry = terrain_hash(&fixture->terrain);
    fixture->terrain.sea_level_m = 0;
    CHECK(terrain_hash(&fixture->terrain) != dry);
}

/* the cell between the posts (4, 7), (5, 7), (4, 8), (5, 8): 1, 3, 2, 8 m high */
TEST_F(Ground, normal_and_slope_are_those_of_the_bilinear_patch) {
    Terrain *t = &fixture->terrain;
    t->height[4 + 7 * POSTS_X] = 1;
    t->height[5 + 7 * POSTS_X] = 3;
    t->height[4 + 8 * POSTS_X] = 2;
    t->height[5 + 8 * POSTS_X] = 8;
    /* z = 1 + 2 u + 1 v + 4 u v; at u = 0.25, v = 0.75: dz/dx = 2 + 4 v = 5, dz/dy = 1 + 4 u = 2 */
    Vec3 up = terrain_normal(t, 4.25f, 7.75f);
    CHECK_NEAR(up.x, -5 / sqrt(30), EPS_M);
    CHECK_NEAR(up.y, -2 / sqrt(30), EPS_M);
    CHECK_NEAR(up.z, 1 / sqrt(30), EPS_M);
    CHECK_NEAR(terrain_slope(t, 4.25f, 7.75f, (Vec2){ 0.6f, -0.8f }), 5 * 0.6 - 2 * 0.8, EPS_M);
}

/* 16 bits hold the root of the area: 400 m^2 is 20 m, 1260 steps */
TEST_F(Ground, catchment_is_read_at_the_nearest_post_and_is_0_without_any) {
    Terrain *t = &fixture->terrain;
    CHECK_NEAR(terrain_catchment_m2(t, 4, 7), 0.0, 0.0);
    REQUIRE(terrain_add_catchments(t));
    t->catchment[4 + 7 * POSTS_X] = 1260;
    CHECK_NEAR(terrain_catchment_m2(t, 4.4f, 6.6f), 400.0, 1e-3);
    CHECK_NEAR(terrain_catchment_m2(t, 4.6f, 7), 0.0, 0.0);
}

TEST_F(Ground, hash_sees_the_size_of_two_flat_terrains_with_as_many_posts) {
    Terrain turned;
    if (CHECK(terrain_init(&turned, POSTS_Y, POSTS_X))) {
        CHECK(terrain_hash(&turned) != terrain_hash(&fixture->terrain));
    }
    terrain_shutdown(&turned);
}

TEST_F(Ground, shutdown_leaves_nothing_and_twice_is_harmless) {
    terrain_shutdown(&fixture->terrain);
    CHECK(fixture->terrain.height == NULL);
    CHECK_INT(fixture->terrain.posts_x, 0);
    terrain_shutdown(&fixture->terrain);
}

/* west-east 0.5, south-north 0.25, plus a twist so the slope changes inside the cell:
 * z = x / 2 + y / 4 + x y / 8, exact between posts because the sampler is bilinear */
TEST_F(Ground, sample_gives_the_height_and_both_slopes) {
    shape_twisted_plane(&fixture->terrain);
    TerrainSample s = terrain_sample(&fixture->terrain, 5.25f, 3.5f);
    CHECK_NEAR(s.height_m, 5.25 / 2 + 3.5 / 4 + 5.25 * 3.5 / 8, EPS_M);
    CHECK_NEAR(s.slope_x, 0.5 + 3.5 / 8, EPS_M);
    CHECK_NEAR(s.slope_y, 0.25 + 5.25 / 8, EPS_M);
}

TEST_F(Ground, ground_runs_on_level_past_the_border) {
    shape_twisted_plane(&fixture->terrain);
    TerrainSample west = terrain_sample(&fixture->terrain, -5, 4);
    CHECK_NEAR(west.height_m, 1.0, EPS_M);
    CHECK_NEAR(west.slope_x, 0, 0);
    CHECK_NEAR(west.slope_y, 0.25, EPS_M);
    TerrainSample north = terrain_sample(&fixture->terrain, 4, POSTS_Y + 5);
    CHECK_NEAR(north.slope_x, 0.5 + (POSTS_Y - 1) / 8.0, EDGE_TOLERANCE_M);
    CHECK_NEAR(north.slope_y, 0, 0);
}

TEST_F(Ground, highest_within_bounds_every_height_in_reach) {
    raise_hill(&fixture->terrain);
    Rng rng;
    rng_seed(&rng, 5);
    float highest_above_the_bound_m = -INFINITY;
    for (int32_t i = 0; i < 2000; i++) { /* centres up to 5 m past the border too */
        float x = (POSTS_X + 10) * rng_unit(&rng) - 5, y = (POSTS_Y + 10) * rng_unit(&rng) - 5;
        float reach_m = 3 * rng_unit(&rng);
        float bound = terrain_highest_within(&fixture->terrain, x, y, reach_m);
        float probe_x = x + reach_m * (2 * rng_unit(&rng) - 1);
        float probe_y = y + reach_m * (2 * rng_unit(&rng) - 1);
        float above = terrain_height(&fixture->terrain, probe_x, probe_y) - bound;
        highest_above_the_bound_m = fmaxf(highest_above_the_bound_m, above);
    }
    CHECK(highest_above_the_bound_m <= 1e-6f);
}

/* the posts of the cells in reach and no more: the hill's top is one post further */
TEST_F(Ground, highest_within_ignores_what_is_out_of_reach) {
    raise_hill(&fixture->terrain);
    const float *row = fixture->terrain.height + (int32_t)HILL_CENTRE_M.y * POSTS_X;
    CHECK_NEAR(
        terrain_highest_within(&fixture->terrain, HILL_CENTRE_M.x - 2.5f, HILL_CENTRE_M.y, 1),
        row[(int32_t)HILL_CENTRE_M.x - 1], 0);
}

/* a mean over the same distance each way of an even slope is the slope itself */
TEST(coarse_height_is_the_land_in_large) {
    Terrain t;
    REQUIRE(terrain_init(&t, 70, 41));
    for (int32_t i = 0; i < 70 * 41; i++) {
        t.height[i] = 0.5f * (float)(i % 70) - 0.25f * (float)(i / 70);
    }
    terrain_update_height_bounds(&t);
    CHECK_NEAR(terrain_coarse_height(&t, 21, 17), 0.5f * 21 - 0.25f * 17, 1e-4f);
    CHECK_NEAR(terrain_coarse_height(&t, 40, 24), 0.5f * 40 - 0.25f * 24, 1e-4f);
    /* off the ground the height of its corner, less what the cut squares there miss */
    CHECK_NEAR(terrain_coarse_height(&t, -100, 500), -0.25f * 40, 2);
    CHECK_NEAR(terrain_coarse_height(&t, 500, -100), 0.5f * 69, 2);
    terrain_shutdown(&t);
}

static bool ground_setup(Ground *fixture) {
    return terrain_init(&fixture->terrain, POSTS_X, POSTS_Y);
}

static void ground_teardown(Ground *fixture) {
    terrain_shutdown(&fixture->terrain);
}

static void raise_hill(Terrain *terrain) {
    terrain_add_hill(terrain, HILL_CENTRE_M, HILL_HEIGHT_M, HILL_RADIUS_M);
}

static void shape_twisted_plane(Terrain *terrain) {
    for (int32_t y = 0; y < POSTS_Y; y++) {
        for (int32_t x = 0; x < POSTS_X; x++) {
            float east = (float)x, north = (float)y;
            terrain->height[x + y * POSTS_X] = east / 2 + north / 4 + east * north / 8;
        }
    }
}
