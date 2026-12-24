/* paths over made-up land: a ridge with one gap, a river with a ford, a pond */
#include "check.h"

#include <math.h>

#include "footways.h"

#define POSTS 200
#define RIDGE_Y 100
#define GAP_X 160
#define RIVER_X 60

static const Vec2 SOUTH_M = { 100, 40 }, NORTH_M = { 100, 160 };

typedef struct {
    Terrain terrain;
    FootwayPlan plan;
    FootwayGround ground;
    Footways ways;
    Vec2 line[FOOTWAY_MOST_POINTS];
    int32_t count;
} Walk;

static bool walk_setup(Walk *fixture);
static void walk_teardown(Walk *fixture);
FIXTURE(Walk, walk_setup, walk_teardown)

static bool find_line(Walk *walk, Vec2 from_m, Vec2 to_m);
static float nearest_m(const Walk *walk, Vec2 at_m);

TEST_F(Walk, path_goes_from_end_to_end_in_short_steps) {
    REQUIRE(find_line(fixture, SOUTH_M, (Vec2){ 150, 60 }));
    const Vec2 *line = fixture->line;
    CHECK_NEAR(vec2_len(vec2_sub(line[0], (Vec2){ 150, 60 })), 0, 1e-3);
    CHECK_NEAR(vec2_len(vec2_sub(line[fixture->count - 1], SOUTH_M)), 0, 1e-3);
    float longest_m = 0;
    for (int32_t i = 1; i < fixture->count; i++) {
        longest_m = fmaxf(longest_m, vec2_len(vec2_sub(line[i], line[i - 1])));
    }
    CHECK(longest_m < 3);
    CHECK_NEAR(footways_cost_m(&fixture->ways, SOUTH_M), 0, 0);
    CHECK(footways_cost_m(&fixture->ways, (Vec2){ 150, 60 }) > 20);
}

TEST_F(Walk, path_over_a_ridge_leads_through_its_gap) {
    for (int32_t i = 0; i < POSTS * POSTS; i++) { /* sides of 45 degrees */
        const int32_t x = i % POSTS, to_crest = 10 - (int32_t)fabsf((float)(i / POSTS - RIDGE_Y));
        const bool is_gap = x > GAP_X - 6 && x < GAP_X + 6;
        fixture->terrain.height[i] += to_crest > 0 && !is_gap ? (float)to_crest : 0;
    }
    REQUIRE(find_line(fixture, SOUTH_M, NORTH_M));
    CHECK(nearest_m(fixture, (Vec2){ GAP_X, RIDGE_Y }) < 6);
}

TEST_F(Walk, nothing_leads_over_a_ridge_without_a_gap_or_into_the_sea) {
    for (int32_t i = 0; i < POSTS * POSTS; i++) {
        const int32_t to_crest = 10 - (int32_t)fabsf((float)(i / POSTS - RIDGE_Y));
        fixture->terrain.height[i] += to_crest > 0 ? (float)to_crest : 0;
    }
    CHECK(!find_line(fixture, SOUTH_M, NORTH_M));
    CHECK_INT(fixture->count, 0);
    CHECK(isinf(footways_cost_m(&fixture->ways, NORTH_M)));
    for (int32_t i = 0; i < POSTS * POSTS; i++) {
        fixture->terrain.height[i] = 5;
    }
    fixture->terrain.sea_level_m = 4.8f; /* the waves reach it */
    CHECK(!find_line(fixture, SOUTH_M, NORTH_M));
}

/* level all the way, but on a slope of 35 degrees */
TEST_F(Walk, nothing_leads_along_a_steep_hillside) {
    const Vec2 west_m = { 40, 100 }, east_m = { 160, 100 };
    for (int32_t i = 0; i < POSTS * POSTS; i++) {
        fixture->terrain.height[i] = 5 + 0.7f * (float)(i / POSTS);
    }
    CHECK(!find_line(fixture, west_m, east_m));
    for (int32_t i = 0; i < POSTS * POSTS; i++) {
        fixture->terrain.height[i] = 5 + 0.4f * (float)(i / POSTS);
    }
    CHECK(find_line(fixture, west_m, east_m));
}

/* 12 m aside: that is worth the way. Its corners are rounded, so it is not hit in the middle */
TEST_F(Walk, path_crosses_a_river_at_the_ford) {
    REQUIRE(terrain_add_catchments(&fixture->terrain));
    for (int32_t y = 0; y < POSTS; y++) {
        for (int32_t x = RIVER_X; x < RIVER_X + 3; x++) {
            fixture->terrain.catchment[x + y * POSTS] = (uint16_t)(100 * CATCHMENT_STEPS_PER_M);
        }
    }
    fixture->plan.ford_m = (Vec2){ RIVER_X + 1, 52 };
    REQUIRE(find_line(fixture, SOUTH_M, (Vec2){ 30, 40 }));
    CHECK_NEAR(nearest_m(fixture, fixture->plan.ford_m), 0, 9);
}

/* The bed is 7 m wide and its line one post, between two nodes: walking along it is no way out. */
TEST_F(Walk, path_crosses_a_river_squarely_and_does_not_follow_it) {
    REQUIRE(terrain_add_catchments(&fixture->terrain));
    for (int32_t y = 0; y < POSTS; y++) {
        fixture->terrain.catchment[RIVER_X + 1 + y * POSTS] =
            (uint16_t)(240 * CATCHMENT_STEPS_PER_M);
    }
    REQUIRE(find_line(fixture, (Vec2){ RIVER_X - 8, 40 }, (Vec2){ RIVER_X + 10, 160 }));
    float in_bed_m = 0;
    for (int32_t i = 1; i < fixture->count; i++) {
        const Vec2 step = vec2_sub(fixture->line[i], fixture->line[i - 1]);
        in_bed_m += fabsf(fixture->line[i].x - (RIVER_X + 1)) < 3.5f ? vec2_len(step) : 0;
    }
    CHECK(in_bed_m > 5 && in_bed_m < 12);
}

TEST_F(Walk, path_goes_round_the_pond_unless_it_leads_there) {
    REQUIRE(find_line(fixture, SOUTH_M, NORTH_M));
    fixture->plan.pond_m = fixture->line[fixture->count / 2]; /* right in its way */
    fixture->plan.pond_radius_m = 15;
    REQUIRE(find_line(fixture, SOUTH_M, NORTH_M));
    CHECK(nearest_m(fixture, fixture->plan.pond_m) > 12);
    CHECK(find_line(fixture, SOUTH_M, fixture->plan.pond_m));
}

static bool walk_setup(Walk *fixture) {
    if (!terrain_init(&fixture->terrain, POSTS, POSTS)) {
        return false;
    }
    for (int32_t i = 0; i < POSTS * POSTS; i++) {
        fixture->terrain.height[i] = 5;
    }
    fixture->plan = (FootwayPlan){ .seed = 7, .pond_m = { -100, -100 }, .ford_m = { -100, -100 } };
    return true;
}

static void walk_teardown(Walk *fixture) {
    footways_free(&fixture->ways);
    footway_ground_free(&fixture->ground);
    terrain_shutdown(&fixture->terrain);
}

/* false when there is none; may be called again once the land has changed */
static bool find_line(Walk *walk, Vec2 from_m, Vec2 to_m) {
    footways_free(&walk->ways);
    footway_ground_free(&walk->ground);
    walk->count = 0;
    if (!footway_ground_init(&walk->ground, &walk->terrain, &walk->plan) ||
        !footways_find(&walk->ways, &walk->ground, from_m)) {
        return false;
    }
    walk->count = footways_line(&walk->ways, to_m, walk->line);
    return walk->count > 0;
}

/* how close the path comes to a point */
static float nearest_m(const Walk *walk, Vec2 at_m) {
    float nearest = INFINITY;
    for (int32_t i = 0; i < walk->count; i++) {
        nearest = fminf(nearest, vec2_len(vec2_sub(walk->line[i], at_m)));
    }
    return nearest;
}
