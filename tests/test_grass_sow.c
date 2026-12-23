#include "check.h"

#include <math.h>
#include <stdlib.h>

#include "grass_sow.h"
#include "sim.h"
#include "terrain_island.h"

#define POSTS 128 /* 128 x 128 m, all of it one kind of place in each test */
#define SEED 11

typedef struct {
    Terrain terrain;
    SimClock clock;
    GroundGrid grid;
    Grass grass;
} Land;

typedef struct {
    float cover;    /* mean share of the ground under grass */
    float tall;     /* share of the tufts that are Imperata */
    uint32_t tufts; /* cells that are not bare */
} Growth;

static bool land_setup(Land *fixture);
static void land_teardown(Land *fixture);
static Growth sow_folds(Land *land, float height_m, float slope);
static Growth growth_of(const Grass *grass, GroundRect rect);

FIXTURE(Land, land_setup, land_teardown)

TEST_F(Land, plain_is_thick_with_grass_and_beach_and_sea_bed_are_bare) {
    CHECK_NEAR(sow_folds(fixture, 5, 0).cover, 0.68, 0.08);
    CHECK_INT(sow_folds(fixture, 1.1f, 0).tufts, 0); /* sand */
    CHECK_INT(sow_folds(fixture, -2, 0).tufts, 0);
}

TEST_F(Land, grass_gets_thicker_from_the_beach_to_the_plain) {
    const float low = sow_folds(fixture, 1.28f, 0).cover,
                higher = sow_folds(fixture, 1.38f, 0).cover;
    CHECK(low > 0);
    CHECK(low < 0.6f * higher);
    CHECK(higher < 0.9f * sow_folds(fixture, 1.5f, 0).cover);
}

/* rise over run: 17, 27 and 31 degrees */
TEST_F(Land, gentle_slopes_are_as_green_as_the_plain_and_rock_is_bare) {
    const float plain = sow_folds(fixture, 6, 0).cover;
    CHECK_REL(sow_folds(fixture, 6, 0.3f).cover, plain, 0.1);
    const float steep = sow_folds(fixture, 6, 0.5f).cover;
    CHECK(steep > 0.05f * plain && steep < 0.6f * plain);
    CHECK_INT(sow_folds(fixture, 6, 0.61f).tufts, 0);
}

TEST_F(Land, heights_are_thinner_and_shorter_than_the_plain) {
    const Growth plain = sow_folds(fixture, 5, 0), ridge = sow_folds(fixture, 45, 0);
    CHECK(ridge.cover > 0.2f * plain.cover && ridge.cover < 0.8f * plain.cover);
    CHECK(plain.tall > 0.55f);
    CHECK(ridge.tall < 0.4f);
}

/* the stream runs north along x = 60 m, the ground beside it is moist */
TEST_F(Land, streams_run_bare_and_moist_ground_grows_taller) {
    const GroundRect bed = { 238, 0, 242, POSTS * 4 }, beside = { 100, 0, 230, POSTS * 4 };
    sow_folds(fixture, 5, 0);
    const Growth dry = growth_of(&fixture->grass, beside);
    REQUIRE(terrain_add_catchments(&fixture->terrain));
    for (int32_t i = 0; i < POSTS * POSTS; i++) {
        const float root_m = i % POSTS == 60 ? 90.0f : 32.0f;
        fixture->terrain.catchment[i] = (uint16_t)(root_m * CATCHMENT_STEPS_PER_M);
    }
    sow_folds(fixture, 5, 0);
    const Growth moist = growth_of(&fixture->grass, beside);
    CHECK_INT(growth_of(&fixture->grass, bed).tufts, 0);
    CHECK_REL(moist.cover, dry.cover, 1e-6);
    CHECK(moist.tall > dry.tall + 0.1f);
}

/* the island the game starts on */
TEST(island_is_green_around_home_bare_at_the_shore_and_the_same_for_the_same_seed) {
    static Sim sim;
    REQUIRE(sim_init(&sim, &(SimConfig){ .seed = 7, .ground = SIM_GROUND_ISLAND }));
    grass_sow(&sim.grass, &sim.terrain);
    const uint32_t first = sim.grass.fields_hash;
    const int32_t home_ix = (int32_t)ISLAND_HOME_X_M * 4, home_iy = (int32_t)ISLAND_HOME_Y_M * 4;
    const GroundRect home = { home_ix - 160, home_iy - 80, home_ix + 160, home_iy + 160 };
    CHECK(growth_of(&sim.grass, home).cover > 0.3f);
    int32_t wrong = 0;
    for (int32_t i = 0; i < sim.ground.cols * sim.ground.rows; i += 7) {
        const GroundCell cell = { i % sim.ground.cols, i / sim.ground.cols };
        const Vec2 at = ground_cell_centre(cell);
        wrong += sim.grass.cover[i] > 0 && terrain_height(&sim.terrain, at.x, at.y) < 1.2f;
    }
    CHECK_INT(wrong, 0);
    grass_sow(&sim.grass, &sim.terrain);
    CHECK(sim.grass.fields_hash == first);
    sim_shutdown(&sim);
}

static bool land_setup(Land *fixture) {
    clock_init(&fixture->clock);
    if (!terrain_init(&fixture->terrain, POSTS, POSTS)) {
        return false;
    }
    fixture->terrain.sea_level_m = 0;
    return ground_init(&fixture->grid, (GroundRect){ 0, 0, POSTS * 4, POSTS * 4 },
                       &fixture->clock) &&
           grass_init(&fixture->grass, &fixture->grid, SEED);
}

static void land_teardown(Land *fixture) {
    grass_shutdown(&fixture->grass);
    ground_shutdown(&fixture->grid);
    terrain_shutdown(&fixture->terrain);
}

/* Folded ground, height_m high on average: it climbs by slope for 12 m, then falls by it. */
static Growth sow_folds(Land *land, float height_m, float slope) {
    Terrain *t = &land->terrain;
    for (int32_t i = 0; i < POSTS * POSTS; i++) {
        const int32_t along_m = i % POSTS % 24;
        t->height[i] = height_m + slope * (float)((along_m < 12 ? along_m : 24 - along_m) - 6);
    }
    terrain_update_height_bounds(t);
    grass_sow(&land->grass, t);
    /* without the last metre, where the ground runs on level beyond the last post */
    return growth_of(&land->grass, (GroundRect){ 0, 0, (POSTS - 1) * 4, (POSTS - 1) * 4 });
}

static Growth growth_of(const Grass *grass, GroundRect rect) {
    Growth growth = { 0, 0, 0 };
    for (int32_t iy = rect.iy0; iy < rect.iy1; iy++) {
        for (int32_t ix = rect.ix0; ix < rect.ix1; ix++) {
            const int32_t i = ground_index(grass->grid, ix, iy);
            growth.cover += (float)grass->cover[i] / 255.0f;
            growth.tufts += grass->cover[i] > 0;
            growth.tall += grass->cover[i] > 0 && grass->species[i] == GRASS_IMPERATA;
        }
    }
    growth.cover /= (float)((rect.ix1 - rect.ix0) * (rect.iy1 - rect.iy0));
    growth.tall /= growth.tufts ? (float)growth.tufts : 1;
    return growth;
}
