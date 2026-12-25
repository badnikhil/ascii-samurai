/* The island of the default seed, made once for all tests of this file, and two other seeds. */
#include "check.h"

#include <math.h>
#include <stdlib.h>

#include "fnv.h"
#include "sim.h"
#include "terrain_island.h"

#define SEED 7u
#define POSTS (ISLAND_POSTS * ISLAND_POSTS)
#define MAX_POST_SLOPE 0.7801f /* 38 degrees */

static const Terrain *island(void);
static void check_shape(const Terrain *t);
static int32_t posts_without_a_way_to_the_sea(const Terrain *t);
static float steepest_between_posts(const Terrain *t);
static float home_reach_steepest(const Terrain *t, float reach_m);
static int32_t river_mouths(const Terrain *t, float min_catchment_m2);

/* the recorded value also holds the debug and the release build to the same bits */
TEST(the_same_seed_gives_the_same_island) {
    CHECK_GOLDEN("island_of_seed_7", terrain_hash(island()));
    CHECK_GOLDEN("catchments_of_seed_7", fnv1a_bytes(FNV1A_OFFSET_BASIS, island()->catchment,
                                                     POSTS * sizeof *island()->catchment));
}

TEST(other_seeds_give_other_islands_of_the_same_kind) {
    static const uint32_t SEEDS[] = { 1, 4050964655u };
    for (int32_t i = 0; i < 2; i++) {
        Terrain other;
        REQUIRE(terrain_generate(&other, SEEDS[i]));
        CHECK(terrain_hash(&other) != terrain_hash(island()));
        check_shape(&other);
        terrain_shutdown(&other);
    }
}

TEST(the_default_island_has_its_shape) {
    check_shape(island());
}

/* with the pond and the river beds that the map digs, and the gorge of the waterfall */
TEST(the_sim_is_given_the_island_of_its_seed) {
    Sim sim;
    Terrain dug;
    Biomes biomes;
    const PlacesConfig places = { SEED, { ISLAND_HOME_X_M, ISLAND_HOME_Y_M } };
    REQUIRE(sim_init(&sim, &(SimConfig){ .seed = SEED, .ground = SIM_GROUND_ISLAND }));
    REQUIRE(terrain_generate(&dug, SEED));
    CHECK_INT(terrain_hash(&dug), terrain_hash(island()));
    REQUIRE(biomes_make(&biomes, &dug, &places));
    static Waterfall fall;
    waterfall_make(&fall, &dug, &biomes);
    CHECK_INT(terrain_hash(&sim.terrain), terrain_hash(&dug));
    CHECK(terrain_hash(&dug) != terrain_hash(island()));
    biomes_free(&biomes);
    terrain_shutdown(&dug);
    sim_shutdown(&sim);
}

TEST(the_bounds_the_views_rely_on_are_those_of_the_posts) {
    const Terrain *t = island();
    float lowest = INFINITY, highest = -INFINITY;
    for (int32_t i = 0; i < POSTS; i++) {
        lowest = fminf(lowest, t->height[i]);
        highest = fmaxf(highest, t->height[i]);
    }
    CHECK_NEAR(t->min_height_m, lowest, 0.0);
    CHECK_NEAR(t->max_height_m, highest, 0.0);
}

/* what every seed promises */
static void check_shape(const Terrain *t) {
    int32_t sea_posts = 0, border_land = 0;
    float middle_sum_m = 0;
    for (int32_t i = 0; i < POSTS; i++) {
        int32_t x = i % ISLAND_POSTS, y = i / ISLAND_POSTS;
        bool sea = t->height[i] < t->sea_level_m;
        bool border = x == 0 || y == 0 || x == ISLAND_POSTS - 1 || y == ISLAND_POSTS - 1;
        sea_posts += sea;
        border_land += border && !sea;
        middle_sum_m += abs(x - 512) < 100 && abs(y - 512) < 100 ? t->height[i] : 0;
    }
    float sea_part = (float)sea_posts / POSTS;
    CHECK(sea_part > 0.35f && sea_part < 0.60f);
    CHECK_INT(border_land, 0);
    CHECK(middle_sum_m / (199 * 199) > 5);
    CHECK(t->max_height_m > 35 && t->max_height_m < 75);
    CHECK(steepest_between_posts(t) < MAX_POST_SLOPE);
    CHECK_INT(posts_without_a_way_to_the_sea(t), 0);
    CHECK(river_mouths(t, 10000) >= 2); /* valleys of a hectare and more */
    /* home: dry, within reach of the shore, nowhere steeper than 14 degrees for 30 m around */
    CHECK(terrain_height(t, ISLAND_HOME_X_M, ISLAND_HOME_Y_M) > 1);
    CHECK(home_reach_steepest(t, 30) < 0.25f);
    bool shore = false;
    for (float south_m = 0; south_m < 200; south_m++) {
        shore |= terrain_height(t, ISLAND_HOME_X_M, ISLAND_HOME_Y_M - south_m) < t->sea_level_m;
    }
    CHECK(shore);
}

/* Without a single pit, every way down ends at the sea: it can end nowhere else. */
static int32_t posts_without_a_way_to_the_sea(const Terrain *t) {
    int32_t pits = 0;
    for (int32_t y = 1; y < ISLAND_POSTS - 1; y++) {
        for (int32_t x = 1; x < ISLAND_POSTS - 1; x++) {
            const float *here = t->height + x + y * ISLAND_POSTS;
            float lowest = INFINITY;
            for (int32_t n = 0; n < 9; n++) {
                lowest = fminf(lowest, here[n % 3 - 1 + (n / 3 - 1) * ISLAND_POSTS]);
            }
            pits += here[0] >= t->sea_level_m && lowest >= here[0];
        }
    }
    return pits;
}

static float steepest_between_posts(const Terrain *t) {
    float steepest = 0;
    for (int32_t y = 0; y < ISLAND_POSTS - 1; y++) {
        const float *south = t->height + y * ISLAND_POSTS, *north = south + ISLAND_POSTS;
        for (int32_t x = 0; x < ISLAND_POSTS - 1; x++) {
            steepest = fmaxf(steepest, fabsf(south[x + 1] - south[x]));
            steepest = fmaxf(steepest, fabsf(north[x] - south[x]));
        }
    }
    return steepest;
}

static float home_reach_steepest(const Terrain *t, float reach_m) {
    float steepest = 0;
    for (float dy = -reach_m; dy <= reach_m; dy++) {
        for (float dx = -reach_m; dx <= reach_m; dx++) {
            TerrainSample ground = terrain_sample(t, ISLAND_HOME_X_M + dx, ISLAND_HOME_Y_M + dy);
            steepest = fmaxf(steepest, vec2_len((Vec2){ ground.slope_x, ground.slope_y }));
        }
    }
    return steepest;
}

/* land posts beside the sea through which at least that much land drains */
static int32_t river_mouths(const Terrain *t, float min_catchment_m2) {
    int32_t mouths = 0;
    for (int32_t i = ISLAND_POSTS + 1; i < POSTS - ISLAND_POSTS - 1; i++) {
        bool shore = t->height[i] >= t->sea_level_m &&
                     (t->height[i - 1] < t->sea_level_m || t->height[i + 1] < t->sea_level_m ||
                      t->height[i - ISLAND_POSTS] < t->sea_level_m ||
                      t->height[i + ISLAND_POSTS] < t->sea_level_m);
        float x = (float)(i % ISLAND_POSTS), y = (float)(i / ISLAND_POSTS);
        mouths += shore && terrain_catchment_m2(t, x, y) >= min_catchment_m2;
    }
    return mouths;
}

/* kept until the process ends */
static const Terrain *island(void) {
    static Terrain made;
    if (!made.height && !terrain_generate(&made, SEED)) {
        abort(); /* terrain_generate has said why */
    }
    return &made;
}
