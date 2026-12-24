/* Cut grass grows back: the closed form against its equation, the cells against the closed form. */
#include "check.h"

#include <math.h>

#include "grass_fixture.h"
#include "grass_growth.h"
#include "terrain.h"

#define WORLD_POSTS 96
#define SUMMER_DAY 200

static const GroundRect FIELD = { 32, 16, 320, 368 };
static const Vec2 FOCUS = { 40.0f, 30.0f };
static const GroundCell AWAKE = { 150, 110 }, ASLEEP = { 150, 300 };

typedef struct {
    Terrain terrain;
    SimClock clock;
    GroundGrid grid;
    Grass grass;
} Field;

static bool field_setup(Field *fixture);
static void field_teardown(Field *fixture);
static void run_hours(Field *field, int32_t hours);
static double mean_cm(const Field *field, GroundCell corner);

FIXTURE(Field, field_setup, field_teardown)

TEST(closed_form_solves_the_equation) {
    double length = 5;
    const double dt = 1e-3;
    for (int32_t i = 1; i <= 20000; i++) {
        length += dt * (0.25 * length * (1 - length / 80) + 0.3);
        if (i % 2500 == 0) {
            CHECK_REL(grass_grown_cm(5, 80, (float)(i * dt)), fmin(length, 80), 0.002);
        }
    }
}

/* the owner's measure: from stubble of 5 cm half-grown after a week or so, full after some 20 days
 */
TEST(stubble_is_half_grown_in_ten_days_and_nearly_full_in_twenty) {
    CHECK_NEAR(grass_grown_cm(5, 80, 10), 42, 2);
    CHECK(grass_grown_cm(5, 80, 20) > 72);
    CHECK_NEAR(grass_grown_cm(5, 80, 400), 80, 1e-3);
    CHECK_NEAR(grass_grown_cm(30, 80, 0), 30, 1e-4);
}

TEST(only_the_warm_season_counts) {
    CHECK_NEAR(grass_warm_days(19, 20), 0, 0);      /* January, 5 degrees */
    CHECK_NEAR(grass_warm_days(210, 212), 2, 0.01); /* the end of July, 28 degrees */
    const float april = grass_warm_days(100, 101);
    CHECK(april > 0.1f && april < 0.7f);
    CHECK_NEAR(grass_warm_days(212, 210), 0, 0);
    const float whole = grass_warm_days(100, 140);
    CHECK_NEAR(grass_warm_days(100, 117.3) + grass_warm_days(117.3, 140), whole, 0.1);
}

TEST_F(Field, field_grows_as_the_closed_form_says_whole_centimetres_or_not) {
    run_hours(fixture, 8 * 24);
    const double theory =
        (double)grass_grown_cm(5, 80, grass_warm_days(SUMMER_DAY - 1, SUMMER_DAY + 7));
    CHECK_NEAR(mean_cm(fixture, AWAKE), theory, 1.0);
}

TEST_F(Field, ground_that_slept_has_grown_as_much) {
    run_hours(fixture, 6 * 24);
    ground_prepare_write(&fixture->grid,
                         (GroundRect){ ASLEEP.ix, ASLEEP.iy, ASLEEP.ix + 32, ASLEEP.iy + 32 });
    CHECK(mean_cm(fixture, AWAKE) > 15);
    CHECK_NEAR(mean_cm(fixture, ASLEEP), mean_cm(fixture, AWAKE), 1.0);
}

TEST_F(Field, nothing_grows_in_winter) {
    clock_set_calendar(&fixture->clock, 10, 0);
    ground_step(&fixture->grid, FOCUS, &fixture->clock);
    plant_evenly(&fixture->grass, 5, 80);
    run_hours(fixture, 5 * 24);
    CHECK_NEAR(mean_cm(fixture, AWAKE), 5, 0);
}

TEST_F(Field, full_grown_grass_stays_as_it_is) {
    plant_evenly(&fixture->grass, 80, 80);
    const uint32_t before =
        fixture->grass.length_cm[ground_index(&fixture->grid, AWAKE.ix, AWAKE.iy)];
    run_hours(fixture, 48);
    CHECK_INT(before, 80);
    CHECK_NEAR(mean_cm(fixture, AWAKE), 80, 0);
}

static bool field_setup(Field *fixture) {
    clock_init(&fixture->clock);
    clock_set_calendar(&fixture->clock, SUMMER_DAY, 0);
    if (!terrain_init(&fixture->terrain, WORLD_POSTS, WORLD_POSTS) ||
        !ground_init(&fixture->grid, FIELD, &fixture->clock) ||
        !grass_init(&fixture->grass, &fixture->grid, 21)) {
        return false;
    }
    clock_set_time_scale(&fixture->clock, 600 * SIM_HZ); /* ten minutes a step */
    plant_evenly(&fixture->grass, 5, 80);
    fixture->grass.is_sown = true;
    return true;
}

static void field_teardown(Field *fixture) {
    grass_shutdown(&fixture->grass);
    ground_shutdown(&fixture->grid);
    terrain_shutdown(&fixture->terrain);
}

static void run_hours(Field *field, int32_t hours) {
    for (int32_t i = 0; i < 6 * hours; i++) {
        clock_step(&field->clock);
        ground_step(&field->grid, FOCUS, &field->clock);
        grass_step_growth(&field->grass, &field->clock);
    }
}

/* of 32 x 32 cells */
static double mean_cm(const Field *field, GroundCell corner) {
    double sum = 0;
    for (int32_t i = 0; i < 32 * 32; i++) {
        sum += field->grass
                   .length_cm[ground_index(&field->grid, corner.ix + i % 32, corner.iy + i / 32)];
    }
    return sum / (32 * 32);
}
