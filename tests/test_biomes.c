/* The map of the island: that of the default seed is held to a recorded value; what every map
 * promises is checked on twenty-one others. */
#include "check.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "sim.h"

#define SEED 7u
#define POSTS (ISLAND_POSTS * ISLAND_POSTS)
#define MOST_STEP 0.364f       /* rise over run, 20 degrees */
#define ARRIVED_M 3.0f         /* from the middle of a place; the path ends there */
#define MOST_WADING_M 15.0f    /* a river of 7 m, crossed aslant at a ford */
#define MOST_FROM_HOME_M 30.0f /* the start is moved out of a river, not to another place */
#define LEAST_SHARE 0.02f      /* of the land, for each kind of country */
#define HERO_RUNS_INTO_M 2.0f  /* she has gone round a corner when she is so near to it */
#define HERO_LOOKS_AHEAD 6     /* posts along the way */
#define WALK_STEPS_PER_POST 40 /* more than she needs */

static const Vec2 HOME_M = { ISLAND_HOME_X_M, ISLAND_HOME_Y_M };

typedef struct {         /* the way from the village to every post that a path leads to */
    int32_t from[POSTS]; /* the post before it, itself at the start, -1 where none leads */
    int32_t queue[POSTS];
} Reach;

typedef struct {
    Terrain terrain;
    Biomes biomes;
    float *natural_m; /* the heights that terrain_generate made */
} Island;

static bool island_make(Island *island, uint32_t seed);
static void island_free(Island *island);
static const Island *default_island(void);
static void check_promises(const Island *island);
static void check_shapes(const Island *island);
static void check_places(const Island *island);
static float share_of(const Biomes *biomes, const NamedPlace *place, Biome biome);
static void check_paths(const Island *island);
static void check_beds(const Island *island);
static bool is_by_river(const Terrain *t, int32_t post, float aside_m);
static bool has_left_the_river(const Terrain *t, int32_t post);
static bool goes_on_down(const Terrain *t, int32_t post);
static void check_pond(const Island *island);
static bool follows_the_shape(const Terrain *t, int32_t post, Biome biome);
static void reach_from(const Island *island, Vec2 start_m, Reach *reach);
static bool is_walkable(Biome biome);
static int32_t arrival(const Island *island, const Reach *reach, PlaceKind place);
static int32_t post_of(Vec2 at_m);
static Vec2 point_of(int32_t post);
static bool walk_to(Sim *sim, const Reach *reach, int32_t post);
static float level_at(int32_t from, int32_t to, float part);

/* saves rely on all of these: they never change again */
TEST(the_same_seed_gives_the_same_map) {
    CHECK_GOLDEN("dug_land_of_seed_7", terrain_hash(&default_island()->terrain));
    CHECK_GOLDEN("map_of_seed_7", biomes_hash(&default_island()->biomes));
    Island again;
    REQUIRE(island_make(&again, SEED));
    CHECK_INT(biomes_hash(&again.biomes), biomes_hash(&default_island()->biomes));
    island_free(&again);
}

/* seed 7 does not show every limit: here are a pond that lies low (20), and hard ways and shores */
TEST(other_islands_never_change_either) {
    static const struct {
        uint32_t seed;
        const char *land, *map;
    } HELD[] = { { 20, "dug_land_of_seed_20", "map_of_seed_20" },
                 { 42, "dug_land_of_seed_42", "map_of_seed_42" },
                 { 146, "dug_land_of_seed_146", "map_of_seed_146" },
                 { 2213070494u, "dug_land_of_seed_2213070494", "map_of_seed_2213070494" } };
    for (int32_t i = 0; i < test_part(4); i++) {
        Island island;
        REQUIRE(island_make(&island, HELD[i].seed));
        CHECK_GOLDEN(HELD[i].land, terrain_hash(&island.terrain));
        CHECK_GOLDEN(HELD[i].map, biomes_hash(&island.biomes));
        island_free(&island);
    }
}

TEST(the_default_map_keeps_its_promises) {
    check_promises(default_island());
}

TEST(other_seeds_give_other_maps_that_keep_them_too) {
    static const uint32_t SEEDS[] = { 1,    2,     3,           4,           5,  6,           8,
                                      9,    10,    11,          12,          42, 99,          123,
                                      1000, 31337, 4050964655u, 2379201094u, 29, 2213070494u, 146 };
    const int32_t count = test_part(sizeof SEEDS / sizeof SEEDS[0]);
    for (int32_t i = 0; i < count; i++) {
        Island other;
        REQUIRE(island_make(&other, SEEDS[i]));
        CHECK(biomes_hash(&other.biomes) != biomes_hash(&default_island()->biomes));
        check_promises(&other);
        island_free(&other);
    }
}

/* On every island: first those of the seeds 1 to 150 whose home lies in a river or a brook, and in
 * a soak all the 150. */
TEST(she_appears_on_dry_land_by_her_home) {
    static const uint32_t WET[] = { 9, 17, 22, 24, 31, 38, 45, 58, 72, 84, 128, 132 };
    enum { WET_HOMES = sizeof WET / sizeof WET[0], ALL = 150 };
    const int32_t share = test_share(WET_HOMES);
    const int32_t count = share < WET_HOMES + ALL ? share : WET_HOMES + ALL;
    int32_t moved = 0;
    float farthest_m = 0;
    for (int32_t i = 0; i < count; i++) {
        Island island;
        REQUIRE(island_make(&island, i < WET_HOMES ? WET[i] : (uint32_t)(i - WET_HOMES + 1)));
        const Terrain *t = &island.terrain;
        const Vec2 at_m = biomes_start(&island.biomes, t, HOME_M);
        const float from_home_m = vec2_len(vec2_sub(at_m, HOME_M));
        const Biome here = biomes_at(&island.biomes, at_m.x, at_m.y);
        CHECK(here != BIOME_RIVER && here != BIOME_BROOK);
        CHECK(terrain_height(t, at_m.x, at_m.y) >= biomes_water_level_m(&island.biomes, t, at_m));
        CHECK(i >= WET_HOMES || from_home_m > 0);
        moved += from_home_m > 0;
        farthest_m = fmaxf(farthest_m, from_home_m);
        island_free(&island);
    }
    printf("    start: moved on %d of %d islands, by %.1f m at most\n", moved, count,
           (double)farthest_m);
    CHECK(farthest_m < MOST_FROM_HOME_M);
}

TEST(country_changes_in_a_band_and_not_along_a_line) {
    static uint8_t halves[64 * 64];
    for (int32_t i = 0; i < 64 * 64; i++) {
        halves[i] = i % 64 < 32 ? BIOME_FOREST : BIOME_MEADOW;
    }
    const Biomes biomes = { .posts_x = 64, .posts_y = 64, .biome = halves };
    int32_t forest[64] = { 0 };
    for (int32_t i = 0; i < 64 * 1000; i++) {
        const Vec2 at_m = { (float)(i % 64), 30 };
        forest[i % 64] += biomes_spot(&biomes, at_m, hash_u32((uint32_t)i)) == BIOME_FOREST;
    }
    CHECK_INT(forest[29], 1000); /* the border runs at 31.5 m, the band 1.5 m to either side */
    CHECK(forest[31] > 600 && forest[31] < 720);
    CHECK(forest[32] > 280 && forest[32] < 400);
    CHECK_INT(forest[34], 0);
}

TEST(ground_without_a_map_is_all_meadow) {
    const Biomes none = { 0 };
    CHECK_INT(biomes_at(&none, 3, 4), BIOME_MEADOW);
    CHECK_INT(biomes_spot(&none, (Vec2){ 3, 4 }, 12345), BIOME_MEADOW);
    CHECK_INT(biomes_hash(&none), 0);
}

TEST(water_at_rest_stands_at_the_level_of_the_sea_or_the_pond) {
    const Island *island = default_island();
    const Biomes *biomes = &island->biomes;
    const Terrain *t = &island->terrain;
    CHECK_NEAR(biomes_water_level_m(biomes, t, (Vec2){ 3, 3 }), t->sea_level_m, 0);
    CHECK_NEAR(biomes_water_level_m(biomes, t, HOME_M), t->sea_level_m, 0);
    CHECK_INT(biomes_at(biomes, NAN, NAN), BIOME_SEA); /* the first post */
    CHECK_NEAR(biomes_water_level_m(biomes, t, (Vec2){ NAN, NAN }), t->sea_level_m, 0);
    const Vec2 pond_m = biomes->places[PLACE_POND].at_m, ford_m = biomes->places[PLACE_FORD].at_m;
    CHECK_NEAR(biomes_water_level_m(biomes, t, pond_m), biomes->pond_level_m, 0);
    CHECK_INT(biomes_at(biomes, ford_m.x, ford_m.y), BIOME_RIVER);
    const float deep_m =
        biomes_water_level_m(biomes, t, ford_m) - terrain_height(t, ford_m.x, ford_m.y);
    CHECK(deep_m >= 0.2f && deep_m <= 0.6f);
}

/* the sea comes into the mouths of the rivers, and the level goes on from one into the other */
TEST(level_of_the_water_hardly_steps_where_a_river_meets_the_sea) {
    const Biomes *biomes = &default_island()->biomes;
    float highest_step_m = 0;
    int32_t mouths = 0;
    for (int32_t post = ISLAND_POSTS; post < POSTS; post++) {
        for (int32_t i = 0; i < 2; i++) {
            const int32_t beside = i == 0 ? post - 1 : post - ISLAND_POSTS;
            const Biome here = (Biome)biomes->biome[post], there = (Biome)biomes->biome[beside];
            if ((here == BIOME_SEA && there == BIOME_RIVER) ||
                (here == BIOME_RIVER && there == BIOME_SEA)) {
                highest_step_m = fmaxf(
                    highest_step_m, fabsf(level_at(post, post, 0) - level_at(beside, beside, 0)));
                mouths++;
            }
        }
    }
    printf("    mouths: the level steps by up to %.2f m\n", (double)highest_step_m);
    CHECK(mouths > 10);
    CHECK(highest_step_m < 0.4f);
}

/* Between a post of the pond and its dry neighbour the level is the same all the way, so the
 * ground cuts the water and not the edge of a post. */
TEST(level_of_the_pond_reaches_over_its_shore) {
    const Biomes *biomes = &default_island()->biomes;
    int32_t shore = 0, cut_off = 0;
    for (int32_t post = ISLAND_POSTS; post < POSTS; post++) {
        for (int32_t i = 0; i < 2; i++) {
            const int32_t beside = i == 0 ? post - 1 : post - ISLAND_POSTS;
            if ((biomes->biome[post] == BIOME_POND) != (biomes->biome[beside] == BIOME_POND)) {
                shore++;
                cut_off += level_at(post, beside, 0.2f) != biomes->pond_level_m ||
                           level_at(post, beside, 0.8f) != biomes->pond_level_m;
            }
        }
    }
    CHECK(shore > 50);
    CHECK_INT(cut_off, 0);
}

/* The real one, with her legs and what stops them, along the paths of the map to all places. */
TEST(she_can_walk_to_every_place) {
    static Sim sim;
    static Reach reach;
    REQUIRE(sim_init(&sim, &(SimConfig){ .seed = SEED, .ground = SIM_GROUND_ISLAND }));
    sim_set_hero(&sim, world_add_entity(&sim.world, (Vec3){ 0 }, HERO_RADIUS_M, HERO_HEIGHT_M));
    const Island *island = default_island();
    reach_from(island, HOME_M, &reach);
    for (int32_t place = 0; place < test_part(PLACE_COUNT); place++) {
        sim_place_hero(&sim, HOME_M);
        const int32_t end = arrival(island, &reach, (PlaceKind)place);
        REQUIRE(end >= 0);
        CHECK(walk_to(&sim, &reach, end));
    }
    sim_shutdown(&sim);
}

static bool island_make(Island *island, uint32_t seed) {
    *island = (Island){ .natural_m = malloc(POSTS * sizeof *island->natural_m) };
    if (!island->natural_m || !terrain_generate(&island->terrain, seed)) {
        return false;
    }
    memcpy(island->natural_m, island->terrain.height, POSTS * sizeof *island->natural_m);
    return biomes_make(&island->biomes, &island->terrain, &(PlacesConfig){ seed, HOME_M });
}

static void island_free(Island *island) {
    free(island->natural_m);
    biomes_free(&island->biomes);
    terrain_shutdown(&island->terrain);
}

/* made once for all tests of this file */
static const Island *default_island(void) {
    static Island made;
    if (!made.biomes.biome && !island_make(&made, SEED)) {
        abort();
    }
    return &made;
}

static void check_promises(const Island *island) {
    check_shapes(island);
    check_places(island);
    check_paths(island);
    check_beds(island);
    check_pond(island);
}

/* Only beds and their banks were changed, and only downwards. The water of a river ends at its
 * banks, and its bed always goes on lower down. */
static void check_beds(const Island *island) {
    const Terrain *t = &island->terrain;
    const Vec2 pond_m = island->biomes.places[PLACE_POND].at_m;
    int32_t raised = 0, elsewhere = 0, cut = 0, spills = 0, stuck = 0;
    float deepest_m = 0;
    double sum_m = 0;
    for (int32_t post = 0; post < POSTS; post++) {
        const float cut_m = island->natural_m[post] - t->height[post];
        const float water_m = river_level_m(t, point_of(post));
        const bool on_edge = post % ISLAND_POSTS % (ISLAND_POSTS - 1) == 0 ||
                             post / ISLAND_POSTS % (ISLAND_POSTS - 1) == 0;
        raised += cut_m < 0;
        if (cut_m != 0 && vec2_len(vec2_sub(point_of(post), pond_m)) > 28) {
            elsewhere += !is_by_river(t, post, 4);
            cut++;
            sum_m += (double)cut_m;
            deepest_m = fmaxf(deepest_m, cut_m);
        }
        if (on_edge || t->height[post] < t->sea_level_m) {
            continue;
        }
        spills += t->height[post] < water_m && has_left_the_river(t, post);
        stuck += terrain_post_root_m(t, post) >= RIVER_ROOT_M && !goes_on_down(t, post);
    }
    printf("    rivers: %d posts cut by %.2f m on average, %.2f at most\n", cut, sum_m / cut,
           (double)deepest_m);
    CHECK_INT(raised, 0);
    CHECK_INT(elsewhere, 0);
    CHECK_INT(spills, 0);
    CHECK_INT(stuck, 0);
    CHECK(deepest_m < 1.6f);
}

/* within the water of a river at its usual depth, and so many metres more */
static bool is_by_river(const Terrain *t, int32_t post, float aside_m) {
    enum { REACH = 9 };
    for (int32_t i = 0; i < (2 * REACH + 1) * (2 * REACH + 1); i++) {
        const int32_t x = post % ISLAND_POSTS + i % (2 * REACH + 1) - REACH;
        const int32_t y = post / ISLAND_POSTS + i / (2 * REACH + 1) - REACH;
        if (x < 0 || y < 0 || x >= ISLAND_POSTS || y >= ISLAND_POSTS) {
            continue;
        }
        const int32_t near = x + y * ISLAND_POSTS;
        const float root_m = terrain_post_root_m(t, near);
        const float to_m = vec2_len(vec2_sub(point_of(near), point_of(post)));
        if (root_m >= RIVER_ROOT_M && to_m <= river_half_width_m(root_m) + aside_m) {
            return true;
        }
    }
    return false;
}

/* 1 m beyond where the water should end, and next to water that is not */
static bool has_left_the_river(const Terrain *t, int32_t post) {
    if (is_by_river(t, post, 1)) {
        return false;
    }
    for (int32_t i = 0; i < 9; i++) {
        const int32_t next = post + i % 3 - 1 + (i / 3 - 1) * ISLAND_POSTS;
        if (t->height[next] < river_level_m(t, point_of(next)) && is_by_river(t, next, 1)) {
            return true;
        }
    }
    return false;
}

static bool goes_on_down(const Terrain *t, int32_t post) {
    for (int32_t i = 0; i < 9; i++) {
        const int32_t next = post + i % 3 - 1 + (i / 3 - 1) * ISLAND_POSTS;
        if (t->height[next] < t->height[post] && t->catchment[next] >= t->catchment[post]) {
            return true;
        }
    }
    return false;
}

/* Water poured in until it stands as high as the freeboard allows does not get away, it is deep in
 * the middle, and the shore is gentle. */
static void check_pond(const Island *island) {
    const Terrain *t = &island->terrain;
    const NamedPlace *pond = &island->biomes.places[PLACE_POND];
    const float level_m = island->biomes.pond_level_m, brim_m = level_m + POND_FREEBOARD_M - 1e-4f;
    static bool is_wet[POSTS];
    static int32_t queue[POSTS];
    memset(is_wet, 0, sizeof is_wet);
    int32_t first = 0, end = 0;
    queue[end++] = post_of(pond->at_m);
    is_wet[queue[0]] = true;
    int32_t far = 0, area = 0, dry = 0;
    float steepest = 0;
    while (first < end && far == 0) {
        const int32_t post = queue[first++];
        far += vec2_len(vec2_sub(point_of(post), pond->at_m)) > pond->radius_m + 6;
        area += t->height[post] < level_m;
        steepest = fmaxf(steepest, terrain_post_slope(t, post % ISLAND_POSTS, post / ISLAND_POSTS));
        for (int32_t i = 0; i < 9; i++) {
            const int32_t next = post + i % 3 - 1 + (i / 3 - 1) * ISLAND_POSTS;
            if (!is_wet[next] && t->height[next] < brim_m) {
                is_wet[next] = true;
                queue[end++] = next;
            }
        }
    }
    for (int32_t post = 0; post < POSTS; post++) {
        dry += island->biomes.biome[post] == BIOME_POND &&
               !(is_wet[post] && t->height[post] < level_m);
    }
    const float deep_m = level_m - terrain_height(t, pond->at_m.x, pond->at_m.y);
    printf("    pond: level %.2f m, %.2f m deep, %d m2, steepest shore %.2f\n", (double)level_m,
           (double)deep_m, area, (double)steepest);
    CHECK_INT(far, 0);
    CHECK_INT(dry, 0);
    CHECK(deep_m > 0.8f && deep_m < 1.3f);
    CHECK(area > 500);
    CHECK(steepest < 0.5f);
}

/* every post is of a known kind, each kind of country has its share, and where the shape of the
 * land decides, the map says what ground_material_at does */
static void check_shapes(const Island *island) {
    int32_t posts[BIOME_COUNT] = { 0 }, against_shape = 0, land = 0;
    for (int32_t post = 0; post < POSTS; post++) {
        const Biome biome = (Biome)island->biomes.biome[post];
        REQUIRE(biome < BIOME_COUNT);
        posts[biome]++;
        land += biome != BIOME_SEA;
        against_shape += !follows_the_shape(&island->terrain, post, biome);
    }
    CHECK_INT(against_shape, 0);
    static const Biome COUNTRY[] = { BIOME_MEADOW,  BIOME_BEACH,  BIOME_ROCK,
                                     BIOME_WETLAND, BIOME_FOREST, BIOME_BAMBOO };
    for (size_t i = 0; i < sizeof COUNTRY / sizeof COUNTRY[0]; i++) {
        CHECK((float)posts[COUNTRY[i]] > LEAST_SHARE * (float)land);
    }
    static const Biome LINES[] = { BIOME_RIVER, BIOME_POND, BIOME_PATH, BIOME_VILLAGE,
                                   BIOME_BROOK };
    for (size_t i = 0; i < sizeof LINES / sizeof LINES[0]; i++) {
        CHECK(posts[LINES[i]] > 200);
    }
}

static bool follows_the_shape(const Terrain *t, int32_t post, Biome biome) {
    const float above_sea_m = t->height[post] - t->sea_level_m;
    if (above_sea_m < 0 || biome == BIOME_SEA) {
        return above_sea_m < 0 && biome == BIOME_SEA;
    }
    const float slope = terrain_post_slope(t, post % ISLAND_POSTS, post / ISLAND_POSTS);
    if (slope > GROUND_ROCK_SLOPE || biome == BIOME_ROCK) {
        return slope > GROUND_ROCK_SLOPE && biome == BIOME_ROCK;
    }
    const bool has_bed = terrain_post_root_m(t, post) >= RIVER_ROOT_M / 2;
    if (has_bed && biome != BIOME_POND) { /* which may cover a brook */
        return biome == BIOME_BROOK || biome == BIOME_RIVER;
    }
    return biome != BIOME_BROOK && (biome != BIOME_BEACH || above_sea_m < GROUND_SHORE_M);
}

/* all places are there, apart from each other, and a path that is nowhere steep leads there */
static void check_places(const Island *island) {
    static Reach reach;
    const NamedPlace *places = island->biomes.places;
    reach_from(island, HOME_M, &reach);
    for (PlaceKind place = 0; place < PLACE_COUNT; place++) {
        CHECK(arrival(island, &reach, place) >= 0);
        for (PlaceKind other = 0; other < place; other++) {
            CHECK(vec2_len(vec2_sub(places[place].at_m, places[other].at_m)) > 20);
        }
    }
    CHECK(places[PLACE_NORTH].at_m.y > places[PLACE_PASS].at_m.y);
    CHECK(places[PLACE_PASS].at_m.y > places[PLACE_VILLAGE].at_m.y);
    static const struct {
        PlaceKind place;
        Biome biome;
    } GROUND[] = { { PLACE_VILLAGE, BIOME_PATH },
                   { PLACE_POND, BIOME_POND },
                   { PLACE_FORD, BIOME_RIVER },
                   { PLACE_BEACH, BIOME_BEACH },
                   { PLACE_NORTH, BIOME_BEACH } };
    for (size_t i = 0; i < sizeof GROUND / sizeof GROUND[0]; i++) {
        const Vec2 at_m = places[GROUND[i].place].at_m;
        int32_t found = 0; /* within 2 m */
        for (int32_t k = 0; k < 25; k++) {
            const float x = at_m.x + (float)(k % 5 - 2), y = at_m.y + (float)(k / 5 - 2);
            found += biomes_at(&island->biomes, x, y) == GROUND[i].biome;
        }
        CHECK(found > 0);
    }
    CHECK(share_of(&island->biomes, &places[PLACE_FOREST], BIOME_FOREST) > 0.85f);
    CHECK(share_of(&island->biomes, &places[PLACE_BAMBOO], BIOME_BAMBOO) > 0.4f);
    CHECK(vec2_len(vec2_sub(places[PLACE_SHRINE].at_m, places[PLACE_PASS].at_m)) >= 100);
}

/* of what belongs to a place; the path there does not count against it */
static float share_of(const Biomes *biomes, const NamedPlace *place, Biome biome) {
    int32_t of_it = 0, all = 0;
    for (int32_t post = 0; post < POSTS; post++) {
        if (vec2_len(vec2_sub(point_of(post), place->at_m)) <= place->radius_m) {
            of_it += biomes->biome[post] == biome || biomes->biome[post] == BIOME_PATH;
            all++;
        }
    }
    return (float)of_it / (float)all;
}

/* The lines that are kept lead from end to end, over rivers but not along them, and from one point
 * to the next they are not steep, also after the digging. */
static void check_paths(const Island *island) {
    const Terrain *t = &island->terrain;
    const Biomes *biomes = &island->biomes;
    float longest_m = 0, steepest = 0;
    for (PlaceKind place = 0; place < PLACE_COUNT; place++) {
        const Vec2 *line = biomes->path_points + biomes->paths[place].first;
        const int32_t count = biomes->paths[place].count;
        const Vec2 from_m = place == PLACE_VILLAGE ? HOME_M : biomes->places[place].at_m;
        const PlaceKind to = place == PLACE_NORTH ? PLACE_PASS : PLACE_VILLAGE;
        REQUIRE(count > 10);
        CHECK(vec2_len(vec2_sub(line[0], from_m)) < 2);
        CHECK(vec2_len(vec2_sub(line[count - 1], biomes->places[to].at_m)) < 2);
        float wading_m = 0;
        for (int32_t i = 1; i < count; i++) {
            const Vec2 a = line[i - 1], b = line[i], middle = vec2_lerp(a, b, 0.5f);
            const float step_m = vec2_len(vec2_sub(b, a));
            const float climb =
                fabsf(terrain_height(t, b.x, b.y) - terrain_height(t, a.x, a.y)) / step_m;
            const Biome there = biomes_at(biomes, middle.x, middle.y);
            const bool wades = there == BIOME_RIVER || there == BIOME_SEA; /* a river's mouth */
            wading_m = wades ? wading_m + step_m : 0;
            longest_m = fmaxf(longest_m, wading_m);
            steepest = fmaxf(steepest, climb);
        }
    }
    printf("    paths: %.1f m of river in one piece, steepest %.2f\n", (double)longest_m,
           (double)steepest);
    CHECK(longest_m < MOST_WADING_M);
    CHECK(steepest < MOST_STEP);
}

/* breadth first, over what is_walkable, by steps that are not too steep */
static void reach_from(const Island *island, Vec2 start_m, Reach *reach) {
    const float *height_m = island->terrain.height;
    for (int32_t post = 0; post < POSTS; post++) {
        reach->from[post] = -1;
    }
    int32_t first = 0, end = 0;
    reach->queue[end++] = post_of(start_m);
    reach->from[reach->queue[0]] = reach->queue[0];
    while (first < end) {
        const int32_t post = reach->queue[first++];
        for (int32_t i = 0; i < 9; i++) {
            const int32_t aside = i % 3 - 1, ahead = i / 3 - 1;
            const int32_t next = post + aside + ahead * ISLAND_POSTS;
            const float run_m = sqrtf((float)(aside * aside + ahead * ahead));
            if (reach->from[next] < 0 && is_walkable((Biome)island->biomes.biome[next]) &&
                fabsf(height_m[next] - height_m[post]) <= MOST_STEP * run_m) {
                reach->from[next] = post;
                reach->queue[end++] = next;
            }
        }
    }
}

/* paths, and what they leave no trace on */
static bool is_walkable(Biome biome) {
    return biome == BIOME_PATH || biome == BIOME_BEACH || biome == BIOME_RIVER ||
           biome == BIOME_BROOK;
}

/* the post by the place that a path leads to, or -1; the pond is reached at its shore */
static int32_t arrival(const Island *island, const Reach *reach, PlaceKind place) {
    const NamedPlace *there = &island->biomes.places[place];
    const float near_m = place == PLACE_POND ? 2 * POND_RADIUS_M : ARRIVED_M;
    int32_t nearest = -1;
    float nearest_m = near_m;
    for (int32_t post = 0; post < POSTS; post++) {
        const float to_m = vec2_len(vec2_sub(point_of(post), there->at_m));
        if (reach->from[post] >= 0 && to_m <= nearest_m) {
            nearest = post;
            nearest_m = to_m;
        }
    }
    return nearest;
}

static int32_t post_of(Vec2 at_m) {
    return (int32_t)(at_m.x + 0.5f) + (int32_t)(at_m.y + 0.5f) * ISLAND_POSTS;
}

static Vec2 point_of(int32_t post) {
    return (Vec2){ (float)(post % ISLAND_POSTS), (float)(post / ISLAND_POSTS) };
}

/* from home, by the arrow keys as it were: always towards a point a few posts further on */
static bool walk_to(Sim *sim, const Reach *reach, int32_t post) {
    static int32_t way[POSTS];
    int32_t count = 0, next = 0;
    for (; reach->from[post] != post; post = reach->from[post]) {
        way[count++] = post;
    }
    const Entity *hero = &sim->world.ents[sim->hero_entity];
    for (int32_t step = 0; step < count * WALK_STEPS_PER_POST; step++) {
        const Vec2 her_m = { hero->pos.x, hero->pos.y };
        const Vec2 to_m = vec2_sub(point_of(way[count - 1 - next]), her_m);
        if (vec2_len(to_m) < HERO_RUNS_INTO_M) {
            if (next == count - 1) {
                return true;
            }
            next = next + HERO_LOOKS_AHEAD < count ? next + HERO_LOOKS_AHEAD : count - 1;
            continue;
        }
        Input in = input_neutral();
        in.move = vec2_norm(to_m);
        in.held[ACT_RUN] = true;
        sim_step(sim, &in);
    }
    return false;
}

/* of the water on the default island, on the way from post to post */
static float level_at(int32_t from, int32_t to, float part) {
    const Island *island = default_island();
    return biomes_water_level_m(&island->biomes, &island->terrain,
                                vec2_lerp(point_of(from), point_of(to), part));
}
