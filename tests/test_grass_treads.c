#include <math.h>
#include <stdio.h>

#include "check.h"

#include "grass_bodies.h"
#include "grass_bodies_fixture.h"
#include "grass_fixture.h"
#include "grass_trail.h"

static void tread(Lawn *lawn, GrassTread how);

FIXTURE(Lawn, lawn_setup, lawn_teardown)
FIXTURE(Field, field_setup, lawn_teardown)

/* what stays */
TEST_F(Lawn, tread_on_bare_ground_leaves_nothing) {
    const int32_t i = ground_index(&fixture->grid, PROBE.ix, PROBE.iy);
    fixture->grass.cover[i] = 0;
    tread(fixture, foot_at(ground_cell_centre(PROBE), 60e3f));
    CHECK_INT(fixture->grass.lying[i], 0);
    CHECK_INT(fixture->grass.wear[i], 0);
}

TEST_F(Lawn, tread_of_40_kpa_lays_74_percent_flat_and_half_of_it_is_up_after_4_hours) {
    tread(fixture, foot_at(ground_cell_centre(PROBE), 40e3f));
    CHECK_NEAR(lying(fixture, PROBE), 0.736, 0.01);    /* 1 - exp(-40 / 30) */
    clock_set_time_scale(&fixture->clock, 3600);       /* a minute a step */
    for (int32_t minute = 0; minute < 250; minute++) { /* 6 h * ln 2 = 249.5 minutes */
        clock_step(&fixture->clock);
        ground_step(&fixture->grid, FOCUS, &fixture->clock);
        grass_step_trail(&fixture->grass, &fixture->clock);
    }
    CHECK_NEAR(lying(fixture, PROBE), 0.368, 0.01);
}

TEST_F(Lawn, harder_tread_lays_more_and_a_weaker_one_after_it_changes_nothing) {
    const Vec2 at = ground_cell_centre(PROBE);
    const int32_t i = ground_index(&fixture->grid, PROBE.ix, PROBE.iy);
    tread(fixture, foot_at(at, 60e3f));
    const uint8_t strong = fixture->grass.lying[i], way = fixture->grass.lying_way[i];
    GrassTread weak = foot_at(at, 20e3f);
    weak.way_mps = (Vec2){ 0, -1 };
    step_with(fixture, NULL, (Vec2){ 0, 0 });
    step_with(fixture, NULL, (Vec2){ 0, 0 });
    tread(fixture, weak);
    CHECK_INT(fixture->grass.lying[i], strong);
    CHECK_INT(fixture->grass.lying_way[i], way);
    CHECK(1 - exp(-20.0 / 30) < lying(fixture, PROBE));
}

/* the wind bends the grass to the north: who goes east lays it east, who stands lays it north */
TEST_F(Lawn, shoots_lie_the_way_she_goes_or_where_she_stands_the_way_they_lean) {
    const float speeds_mps[] = { 1.35f, 0 };
    for (int32_t k = 0; k < 2; k++) {
        const GroundCell cell = { PROBE.ix + 8 * k, PROBE.iy };
        GrassTread foot = foot_at(ground_cell_centre(cell), 36e3f);
        foot.way_mps = (Vec2){ speeds_mps[k], 0 };
        for (int32_t i = 0; i < SIM_HZ; i++) {
            step_with(fixture, NULL, (Vec2){ 0, 0.6f });
        }
        tread(fixture, foot);
        const int32_t i = ground_index(&fixture->grid, cell.ix, cell.iy);
        const Vec2 lies = grass_way(fixture->grass.lying_way[i]);
        CHECK_NEAR(k == 0 ? lies.x : lies.y, 1, 0.02);
    }
}

TEST_F(Lawn, forty_treads_make_bare_ground_and_standing_still_is_only_one) {
    const Vec2 at = ground_cell_centre(PROBE);
    for (int32_t i = 0; i < 300; i++) {
        tread(fixture, foot_at(at, 25e3f));
    }
    CHECK_NEAR(wear(fixture, PROBE), 1.0 / 40, 0.5 / 255);
    for (int32_t i = 1; i < 20; i++) {
        step_with(fixture, NULL, (Vec2){ 0, 0 });
        step_with(fixture, NULL, (Vec2){ 0, 0 });
        tread(fixture, foot_at(at, 25e3f));
    }
    CHECK_NEAR(wear(fixture, PROBE), 0.5, 0.05);
    for (int32_t i = 20; i < 42; i++) {
        step_with(fixture, NULL, (Vec2){ 0, 0 });
        step_with(fixture, NULL, (Vec2){ 0, 0 });
        tread(fixture, foot_at(at, 25e3f));
    }
    CHECK_NEAR(wear(fixture, PROBE), 1, 0.02);
}

/* A foot that slides over a cell covers a sliver of it first, and wears it by all it covers: the
 * cells of the line whole, those beside it by half. The foot is 30 cm wide and catches the shoots
 * of 50 cm that stand up to 10 cm beside it. */
TEST_F(Lawn, twenty_walks_along_a_line_wear_half_of_the_grass_on_it) {
    const Vec2 middle = ground_cell_centre(PROBE);
    double worn = 0, worn_beside = 0;
    for (int32_t pass = 0; pass < 20; pass++) {
        GrassTread foot = foot_at((Vec2){ middle.x - 2, middle.y }, 36e3f);
        for (int32_t i = 0; i < 2 * SIM_HZ; i++) {
            tread(fixture, foot);
            foot.at_m.x += 2 * SIM_DT_S;
        }
    }
    for (int32_t col = -4; col < 4; col++) {
        worn += wear(fixture, (GroundCell){ PROBE.ix + col, PROBE.iy }) / 8;
        worn_beside += wear(fixture, (GroundCell){ PROBE.ix + col, PROBE.iy + 1 }) / 8;
    }
    CHECK_NEAR(worn, 0.5, 0.02);
    CHECK_NEAR(worn_beside, 0.25, 0.015);
}

/* A stone of 5 cm radius: on a cap of 2 pi r * 1 mm its 1.4 kg are 43.7 kPa, which lays 77 % of
 * the shoots under it. In turf of 5 cm that is 12 of the 25 cm of a cell, in grass of 50 cm all of
 * it and a tenth of the cells beside it. */
TEST_F(Lawn, rolling_stone_leaves_a_track_that_is_narrow_in_turf) {
    static const struct {
        uint8_t length_cm;
        double middle, beside;
    } CASES[] = { { 5, 0.48, 0 }, { 50, 1, 0.1 } };
    const GroundCell north = { PROBE.ix, PROBE.iy + 1 }, south = { PROBE.ix, PROBE.iy - 1 };
    for (int32_t k = 0; k < 2; k++) {
        plant_evenly(&fixture->grass, CASES[k].length_cm, CASES[k].length_cm);
        for (int32_t i = 0; i < 4 * SIM_HZ; i++) {
            BodyProxy stone = ball_at((Vec2){ 36 + 2 * (float)i * SIM_DT_S, 30.375f }, 0);
            stone.vel_mps.x = 2;
            step_with(fixture, &stone, (Vec2){ 0, 0 });
        }
        CHECK_NEAR(lying(fixture, PROBE), 0.767 * CASES[k].middle, 0.01);
        CHECK_NEAR(lying(fixture, north), 0.767 * CASES[k].beside, 0.01);
        CHECK_NEAR(lying(fixture, south), 0.767 * CASES[k].beside, 0.01);
    }
}

/* awake or asleep */
TEST_F(Field, trail_fades_on_sleeping_ground_as_it_does_on_awake_ground) {
    REQUIRE(!ground_rect_contains(fixture->grid.active, SLEEPER));
    tread(fixture, foot_at(ground_cell_centre(PROBE), 50e3f));
    tread(fixture, foot_at(ground_cell_centre(SLEEPER), 50e3f));
    const int32_t awake = ground_index(&fixture->grid, PROBE.ix, PROBE.iy);
    const int32_t asleep = ground_index(&fixture->grid, SLEEPER.ix, SLEEPER.iy);
    fixture->grass.wear[awake] = fixture->grass.wear[asleep] = 200;
    CHECK_INT(fixture->grass.lying[asleep], fixture->grass.lying[awake]);
    clock_set_time_scale(&fixture->clock, 3600);
    for (int32_t minute = 0; minute < 9 * 60; minute++) {
        clock_step(&fixture->clock);
        ground_step(&fixture->grid, FOCUS, &fixture->clock);
        grass_step_trail(&fixture->grass, &fixture->clock);
    }
    CHECK_INT(fixture->grass.lying[awake], 242 - 96); /* 255 + 64 ln 0.81; 9 h of 256 ticks a day */
    (void)ground_prepare_write(
        &fixture->grid, (GroundRect){ SLEEPER.ix, SLEEPER.iy, SLEEPER.ix + 1, SLEEPER.iy + 1 });
    CHECK_NEAR(fixture->grass.lying[asleep], fixture->grass.lying[awake], 1);
    CHECK_NEAR(fixture->grass.wear[asleep], fixture->grass.wear[awake], 1);
}

TEST_F(Lawn, corners_of_the_awake_ground_rise_and_grow_too) {
    const GroundCell corners[] = { { LAWN.ix0, LAWN.iy0 }, { LAWN.ix1 - 1, LAWN.iy1 - 1 } };
    for (int32_t k = 0; k < 2; k++) {
        const int32_t i = ground_index(&fixture->grid, corners[k].ix, corners[k].iy);
        fixture->grass.wear[i] = fixture->grass.lying[i] = 200;
        grass_trail_catch_up(&fixture->grass, LAWN, 86400);
        CHECK_INT(fixture->grass.lying[i], 0);
        CHECK_NEAR(wear(fixture, corners[k]), 200 / 255.0 - 1 / 40.0, 0.01);
    }
}

TEST_F(Lawn, bare_ground_grows_over_in_forty_days) {
    const int32_t i = ground_index(&fixture->grid, PROBE.ix, PROBE.iy);
    fixture->grass.wear[i] = 255;
    grass_trail_catch_up(&fixture->grass, LAWN, 20.0f * 86400);
    CHECK_NEAR(wear(fixture, PROBE), 0.5, 0.01);
    grass_trail_catch_up(&fixture->grass, LAWN, 20.1f * 86400);
    CHECK_NEAR(wear(fixture, PROBE), 0, 0);
}

TEST_F(Field, tread_on_sleeping_ground_is_in_the_hash) {
    const uint32_t before = grass_hash(&fixture->grass);
    tread(fixture, foot_at(ground_cell_centre(SLEEPER), 50e3f));
    CHECK(grass_hash(&fixture->grass) != before);
}

/* of ground that sleeps the hash knows only what the treads left there */
TEST(way_and_wear_of_a_tread_on_sleeping_ground_are_in_the_hash) {
    uint32_t hashes[3];
    for (int32_t k = 0; k < 3; k++) {
        Lawn lawn;
        REQUIRE(field_setup(&lawn));
        GrassTread foot = foot_at(ground_cell_centre(SLEEPER), 50e3f);
        foot.way_mps = k == 1 ? (Vec2){ 0, 1 } : foot.way_mps;
        lawn.grass.wear[ground_index(&lawn.grid, SLEEPER.ix, SLEEPER.iy)] = k == 2 ? 90 : 0;
        tread(&lawn, foot);
        hashes[k] = grass_hash(&lawn.grass);
        lawn_teardown(&lawn);
    }
    CHECK(hashes[1] != hashes[0]);
    CHECK(hashes[2] != hashes[0]);
}

/* they decide how much the next step wears */
TEST_F(Lawn, treads_that_go_on_and_the_count_of_steps_are_in_the_hash) {
    Grass *grass = &fixture->grass;
    tread(fixture, foot_at(ground_cell_centre(PROBE), 50e3f));
    GrassTrodden *mark = &grass->trodden[grass_mark_index(PROBE)];
    const uint32_t before = grass_hash(grass);
    mark->covered *= 0.5f;
    CHECK(grass_hash(grass) != before);
    mark->covered *= 2;
    CHECK_INT(grass_hash(grass), before);
    mark->from_step++;
    CHECK(grass_hash(grass) != before);
    mark->from_step--;
    grass->step += 2; /* the tread is over */
    const uint32_t later = grass_hash(grass);
    CHECK(later != before);
    mark->covered = 0;
    CHECK_INT(grass_hash(grass), later);
}

TEST_F(Lawn, grass_after_a_walk_is_the_recorded_one) {
    walk(fixture, (Walk){ { 36, 29 }, { 1.2f, 0.5f }, LEG_RADIUS_M, PERSON_M }, 3);
    CHECK_GOLDEN("walk_of_3_seconds", grass_hash(&fixture->grass));
}

static void tread(Lawn *lawn, GrassTread how) {
    grass_step_bodies(&lawn->grass,
                      &(GrassTouch){ .terrain = &lawn->terrain, .treads = &how, .tread_count = 1 },
                      SIM_DT_S);
}
