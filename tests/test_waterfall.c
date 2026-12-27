/* The waterfall: where it is cut into the island, that nothing else of the island changes, its
 * rock, the ways of its water, what the water does to her and to stones, and its sound. */
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "check.h"

#include "waterfall_fixture.h"

#define NO_FALL_SEED 11u

static void valley_free(Valley *made);
static int32_t faults_of_the_stream(const Valley *there);

TEST(seed_7_has_its_fall_and_keeps_it) {
    const Valley *there = valley();
    REQUIRE(there->fall.is_there);
    CHECK_GOLDEN("waterfall_of_seed_7", there->fall.hash);
    CHECK_GOLDEN("rock_of_seed_7", there->rock.hash);
    const Vec2 lip = { there->fall.lip.x, there->fall.lip.y };
    CHECK(vec2_len(vec2_sub(lip, VILLAGE_GATE_M)) < 180);
    CHECK(there->fall.high_m >= 7 && there->fall.high_m <= 10);
    /* towards the camera, which looks 60 degrees north of east */
    CHECK(-there->fall.way.x * 0.5f - there->fall.way.y * 0.866f > 0.9f);
}

TEST(only_the_gorge_is_lower_and_nothing_is_higher) {
    const Valley *there = valley();
    const Vec2 lip = { there->fall.lip.x, there->fall.lip.y };
    int32_t changed = 0;
    bool rises = false, is_far = false, on_a_path = false;
    for (int32_t post = 0; post < POSTS; post++) {
        const float now_m = there->terrain.height[post], was_m = there->before_m[post];
        const Vec2 at = { (float)(post % ISLAND_POSTS), (float)(post / ISLAND_POSTS) };
        rises = rises || now_m > was_m;
        if (now_m < was_m) {
            changed++;
            is_far = is_far || vec2_len(vec2_sub(at, lip)) > 100;
            on_a_path = on_a_path || there->biomes.biome[post] == BIOME_PATH ||
                        there->biomes.biome[post] == BIOME_VILLAGE;
        }
    }
    CHECK(!rises);
    CHECK(!is_far);
    CHECK(!on_a_path);
    CHECK(changed > 300 && changed < 2500);
}

/* on islands of other seeds: the paths of the map were laid before the gorge */
TEST(no_gorge_cuts_a_path) {
    static const uint32_t SEEDS[] = { 13, 27, 14 }; /* there the best place of all would cut one */
    int32_t falls = 0;
    for (int32_t k = 0; k < 3; k++) {
        static Valley other;
        REQUIRE(valley_make(&other, SEEDS[k]));
        const PathSpan last = other.biomes.paths[PLACE_COUNT - 1];
        int32_t cut = 0;
        for (int32_t i = 0; i < last.first + last.count; i++) {
            const Vec2 at = other.biomes.path_points[i];
            const int32_t post = (int32_t)(at.x + 0.5f) + (int32_t)(at.y + 0.5f) * ISLAND_POSTS;
            cut += other.terrain.height[post] < other.before_m[post] - 0.1f;
        }
        CHECK_INT(cut, 0);
        for (int32_t lane = 0; lane < FALL_LANES; lane++) { /* and all its water has a place */
            CHECK(other.flow.lands_s[lane] < (FALL_MOMENTS - 0.5f) * FALL_MOMENT_S);
        }
        falls += other.fall.is_there;
        valley_free(&other);
    }
    CHECK_INT(falls, 3);
}

/* on every island: the stream has water wherever it runs, stays out of the rock, and lies over its
 * bed. The first ones bent away, ran into the columns, lost their water or cut a path. */
TEST(streams_of_many_islands_hold_their_water) {
    static const uint32_t FIRST[] = { 47, 36, 32, 14, 2, 24 };
    for (int32_t k = 0; k < test_part(60); k++) {
        static Valley other;
        const uint32_t seed = k < 6 ? FIRST[k] : (uint32_t)k + 1;
        REQUIRE(valley_make(&other, seed));
        const int32_t faults = faults_of_the_stream(&other);
        if (faults > 0) {
            printf("    seed %u\n", seed);
        }
        CHECK_INT(faults, 0);
        valley_free(&other);
    }
}

/* it wells up as a trickle and swells, not at its full width out of the leaves */
TEST(stream_begins_narrow_at_a_spring) {
    const Waterfall *fall = &valley()->fall;
    const FallLinePoint spring = fall->line[0];
    CHECK(spring.along_m < -20);
    CHECK(spring.half_m < 0.2f);
    const Terrain *t = &valley()->terrain;
    const int32_t post = (int32_t)spring.at.x + (int32_t)spring.at.y * ISLAND_POSTS;
    CHECK_NEAR(terrain_height(t, spring.at.x, spring.at.y), valley()->before_m[post], 0.1);
    for (int32_t i = 1; fall->line[i].along_m < -7; i++) {
        CHECK(fall->line[i].half_m >= fall->line[i - 1].half_m - 0.05f);
    }
}

TEST(a_seed_without_a_fit_valley_is_left_as_it_was) {
    static Valley other;
    REQUIRE(valley_make(&other, NO_FALL_SEED));
    CHECK(!other.fall.is_there);
    CHECK_INT(other.rock.count, 0);
    CHECK_INT(memcmp(other.before_m, other.terrain.height, POSTS * sizeof *other.before_m), 0);
    float level_m;
    CHECK(!waterfall_level_at(&other.fall, HOME_M, &level_m));
    CHECK_NEAR(waterfall_draws_the_eye(&other.fall, HOME_M), 0, 0);
    valley_free(&other);
}

/* along the middle of the stream: the lip over the pool by the height of the fall at once, and from
 * there on the bed and the level never rise again */
TEST(the_stream_falls_once_and_then_runs_downhill) {
    const Waterfall *fall = &valley()->fall;
    const Vec2 before = waterfall_world(fall, (Vec2){ -4.5f, 0 });
    const Vec2 behind = waterfall_world(fall, (Vec2){ 3.0f, 0 });
    const Terrain *t = &valley()->terrain;
    CHECK(terrain_height(t, before.x, before.y) - terrain_height(t, behind.x, behind.y) >
          fall->high_m - 0.3f);
    for (int32_t i = 1; i < fall->line_count; i++) {
        CHECK(fall->line[i].level_m <= fall->line[i - 1].level_m + 1e-4f);
    }
    const FallLinePoint last = fall->line[fall->line_count - 1];
    CHECK(terrain_height(t, last.at.x, last.at.y) < last.level_m); /* there the old bed goes on */
}

TEST(the_pool_holds_its_water_and_is_nowhere_over_her_chest) {
    const Valley *there = valley();
    float deepest_m = 0;
    for (int32_t i = 0; i < 400; i++) {
        const float turn = TAU_F * (float)(i % 40) / 40, far = (float)(i / 40) / 9;
        const Vec2 local = { FALL_POOL_AT_M + far * FALL_POOL_LONG_M * cosf(turn),
                             far * FALL_POOL_WIDE_M * sinf(turn) };
        const Vec2 at = waterfall_world(&there->fall, local);
        const float ground_m = terrain_height(&there->terrain, at.x, at.y);
        deepest_m = fmaxf(deepest_m, there->fall.level_m - ground_m);
    }
    CHECK(deepest_m > 0.8f && deepest_m < 1.0f);
}

/* no gap to look or to step through: over the face every point lies in a column */
TEST(the_face_is_closed_rock_with_a_hollow_behind_the_water) {
    const Valley *there = valley();
    int32_t open = 0;
    for (int32_t i = 0; i < 120; i++) {
        const float y = -5.9f + 0.1f * (float)i;
        bool is_closed = false;
        for (float x = -4.6f; x < 1.5f && !is_closed; x += 0.1f) {
            const Vec2 at = waterfall_world(&there->fall, (Vec2){ x, y });
            const FallColumn *column = fall_rock_at(&there->rock, at);
            is_closed = column && column->top_m > there->fall.lip.z - 1 &&
                        column->foot_m < there->fall.level_m;
        }
        open += !is_closed;
    }
    CHECK_INT(open, 0);
    const FallColumn *roof =
        fall_rock_at(&there->rock, waterfall_world(&there->fall, (Vec2){ -1.0f, 0 }));
    REQUIRE(roof);
    CHECK(roof->foot_m > there->fall.level_m + 2.5f); /* she stands upright under it */
    CHECK(roof->top_m > there->fall.lip.z - 0.2f);
}

static void valley_free(Valley *made) {
    free(made->before_m);
    biomes_free(&made->biomes);
    terrain_shutdown(&made->terrain);
}

/* points without a level, in a column, or under the ground */
static int32_t faults_of_the_stream(const Valley *there) {
    int32_t faults = 0;
    for (int32_t i = 0; i < there->fall.line_count; i++) {
        const FallLinePoint point = there->fall.line[i];
        const float ground_m = terrain_height(&there->terrain, point.at.x, point.at.y);
        float level_m;
        if (point.along_m > -5 && point.along_m < 1) {
            continue; /* it runs over the columns there */
        }
        faults += !waterfall_level_at(&there->fall, point.at, &level_m);
        faults += point.along_m > 1 && ground_m > point.level_m;
        faults += point.along_m > 8 && fall_rock_at(&there->rock, point.at) != NULL;
    }
    return faults;
}
