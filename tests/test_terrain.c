#include "selftest.h"

#include <math.h>

#include "check.h"
#include "terrain.h"

#define EPS 1e-4f
#define HILL_HEIGHT_M 2.5f
#define HILL_RADIUS_M 3.0f

static const Vec2 HILL_CENTRE_M = { 6, 9 }; /* x and y differ: a swapped axis shows */

static int32_t test_new_terrain_is_flat_at_the_asked_size(void);
static int32_t test_init_refuses_fewer_than_two_posts(void);
static int32_t test_height_is_bilinear_between_posts(void);
static int32_t test_height_outside_the_ground_is_the_edge_height(void);
static int32_t test_rows_are_posts_x_apart_on_a_non_square_terrain(void);
static int32_t test_hill_peaks_at_its_centre_and_falls_off(void);
static int32_t test_hills_add_up(void);
static int32_t test_checker_alternates_every_metre(void);
static int32_t test_terrain_hash_sees_the_size_and_every_post(void);
static int32_t test_shutdown_twice_is_harmless(void);

int32_t test_terrain_run(void) {
    return test_new_terrain_is_flat_at_the_asked_size() + test_init_refuses_fewer_than_two_posts() +
           test_height_is_bilinear_between_posts() +
           test_height_outside_the_ground_is_the_edge_height() +
           test_rows_are_posts_x_apart_on_a_non_square_terrain() +
           test_hill_peaks_at_its_centre_and_falls_off() + test_hills_add_up() +
           test_checker_alternates_every_metre() +
           test_terrain_hash_sees_the_size_and_every_post() + test_shutdown_twice_is_harmless();
}

static int32_t test_new_terrain_is_flat_at_the_asked_size(void) {
    int32_t failures = 0;
    Terrain t;
    if (!terrain_init(&t, 16, 8)) {
        CHECK(false, "terrain_init");
        return failures;
    }
    CHECK(t.posts_x == 16 && t.posts_y == 8, "the terrain has the size it was asked for");
    bool flat = true;
    for (int32_t i = 0; i < t.posts_x * t.posts_y; i++) {
        flat = flat && t.height[i] == 0;
    }
    CHECK(flat, "a new terrain is flat at z = 0");
    terrain_shutdown(&t);
    return failures;
}

/* prints the refusal on stderr: that line in the test output is expected */
static int32_t test_init_refuses_fewer_than_two_posts(void) {
    int32_t failures = 0;
    Terrain t;
    bool made = terrain_init(&t, 1, 8);
    CHECK(!made && t.height == NULL, "one post along x is refused and nothing is held");
    terrain_shutdown(&t);
    made = terrain_init(&t, 8, 1);
    CHECK(!made && t.height == NULL, "one post along y is refused too");
    terrain_shutdown(&t);
    made = terrain_init(&t, TERRAIN_MIN_POSTS, TERRAIN_MIN_POSTS);
    CHECK(made, "two posts per axis is the smallest terrain");
    terrain_shutdown(&t);
    return failures;
}

static int32_t test_height_is_bilinear_between_posts(void) {
    int32_t failures = 0;
    Terrain t;
    if (!terrain_init(&t, 3, 3)) {
        CHECK(false, "terrain_init");
        return failures;
    }
    t.height[0 + 0 * 3] = 0;
    t.height[1 + 0 * 3] = 1;
    t.height[0 + 1 * 3] = 2;
    t.height[1 + 1 * 3] = 3;
    CHECK(terrain_height(&t, 1, 1) == 3, "on a post the height is the post's");
    CHECK(fabsf(terrain_height(&t, 0.25f, 0) - 0.25f) < EPS, "a quarter of the way east");
    CHECK(fabsf(terrain_height(&t, 0, 0.5f) - 1.0f) < EPS, "half way north");
    CHECK(fabsf(terrain_height(&t, 0.5f, 0.5f) - 1.5f) < EPS,
          "the cell centre is the mean of four");
    terrain_shutdown(&t);
    return failures;
}

static int32_t test_height_outside_the_ground_is_the_edge_height(void) {
    int32_t failures = 0;
    Terrain t;
    if (!terrain_init(&t, 4, 4)) {
        CHECK(false, "terrain_init");
        return failures;
    }
    for (int32_t i = 0; i < 16; i++) {
        t.height[i] = (float)(i % 4); /* height = x: a ramp rising east, 0 to 3 m */
    }
    CHECK(terrain_height(&t, -50, 1) == 0, "west of the ground is the west edge");
    CHECK(fabsf(terrain_height(&t, 1e9f, 1) - 3.0f) < 2 * (TERRAIN_EDGE_INSET_M - 1),
          "far east of the ground is the east edge, to the millimetre of inset");
    CHECK(fabsf(terrain_height(&t, 2, -7) - 2.0f) < EPS &&
              fabsf(terrain_height(&t, 2, 99) - 2.0f) < EPS,
          "south and north of the ground are the edges too");
    terrain_shutdown(&t);
    return failures;
}

static int32_t test_rows_are_posts_x_apart_on_a_non_square_terrain(void) {
    int32_t failures = 0;
    Terrain t;
    if (!terrain_init(&t, 5, 3)) {
        CHECK(false, "terrain_init");
        return failures;
    }
    for (int32_t y = 0; y < 3; y++) {
        for (int32_t x = 0; x < 5; x++) {
            t.height[x + y * 5] = (float)(x + 10 * y);
        }
    }
    CHECK(terrain_height(&t, 3, 1) == 13, "post (3, 1) of a 5x3 terrain");
    CHECK(fabsf(terrain_height(&t, 2.5f, 0.5f) - 7.5f) < EPS, "and between its rows");
    terrain_shutdown(&t);
    return failures;
}

static int32_t test_hill_peaks_at_its_centre_and_falls_off(void) {
    int32_t failures = 0;
    Terrain t;
    if (!terrain_init(&t, 17, 17)) {
        CHECK(false, "terrain_init");
        return failures;
    }
    terrain_add_hill(&t, HILL_CENTRE_M, HILL_HEIGHT_M, HILL_RADIUS_M);
    const float x = HILL_CENTRE_M.x, y = HILL_CENTRE_M.y;
    CHECK(fabsf(terrain_height(&t, x, y) - HILL_HEIGHT_M) < EPS,
          "the hill is its height at the centre");
    float one_radius_out = HILL_HEIGHT_M * expf(-0.5f);
    CHECK(fabsf(terrain_height(&t, x + HILL_RADIUS_M, y) - one_radius_out) < EPS,
          "one radius east it is exp(-1/2) of the height");
    CHECK(fabsf(terrain_height(&t, x, y - HILL_RADIUS_M) - one_radius_out) < EPS,
          "and the same one radius south");
    CHECK(terrain_height(&t, 16, 0) < 0.01f, "far from the hill the ground is level");
    terrain_shutdown(&t);
    return failures;
}

static int32_t test_hills_add_up(void) {
    int32_t failures = 0;
    Terrain t;
    if (!terrain_init(&t, 17, 17)) {
        CHECK(false, "terrain_init");
        return failures;
    }
    terrain_add_hill(&t, HILL_CENTRE_M, HILL_HEIGHT_M, HILL_RADIUS_M);
    terrain_add_hill(&t, HILL_CENTRE_M, HILL_HEIGHT_M, HILL_RADIUS_M);
    CHECK(fabsf(terrain_height(&t, HILL_CENTRE_M.x, HILL_CENTRE_M.y) - 2 * HILL_HEIGHT_M) < EPS,
          "a second hill adds to the first");
    terrain_shutdown(&t);
    return failures;
}

static int32_t test_checker_alternates_every_metre(void) {
    int32_t failures = 0;
    CHECK(!terrain_checker_light(0.5f, 0.5f) && terrain_checker_light(1.5f, 0.5f),
          "the checker alternates per metre east");
    CHECK(terrain_checker_light(0.5f, 1.5f) && !terrain_checker_light(1.5f, 1.5f),
          "and per metre north");
    return failures;
}

static int32_t test_terrain_hash_sees_the_size_and_every_post(void) {
    int32_t failures = 0;
    Terrain a, b, turned;
    bool made = terrain_init(&a, 16, 8);
    made = terrain_init(&b, 16, 8) && made;
    made = terrain_init(&turned, 8, 16) && made;
    if (made) {
        CHECK(terrain_hash(&a) == terrain_hash(&b), "equal terrains hash equal");
        CHECK(terrain_hash(&a) != terrain_hash(&turned), "16x8 and 8x16 flat terrains hash apart");
        b.height[16 * 8 - 1] = nextafterf(0, 1);
        CHECK(terrain_hash(&a) != terrain_hash(&b), "the hash sees one bit of the last post");
    } else {
        CHECK(false, "terrain_init");
    }
    terrain_shutdown(&a);
    terrain_shutdown(&b);
    terrain_shutdown(&turned);
    return failures;
}

static int32_t test_shutdown_twice_is_harmless(void) {
    int32_t failures = 0;
    Terrain t;
    if (!terrain_init(&t, 4, 4)) {
        CHECK(false, "terrain_init");
        return failures;
    }
    terrain_shutdown(&t);
    CHECK(t.height == NULL && t.posts_x == 0, "a shut-down terrain holds nothing");
    terrain_shutdown(&t);
    return failures;
}
