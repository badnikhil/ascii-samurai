#include "check.h"

#include <math.h>

#include "ground.h"

#define EPS 1e-4
#define HALF_TILE_M 2.001          /* and the float rounding of a focus on a tile's middle line */
#define ELAPSED_TOLERANCE_S 1e-4   /* of a day number turned back into seconds */
#define QUARTER_SECOND_STEPS 15.0f /* the time scale at which a step covers 0.25 s of calendar */
#define ASLEEP_STEPS 600
#define WALK_STEPS 600 /* a multiple of 3 */

enum {
    WIDE_TILE_COLS = 32,
    WIDE_TILE_ROWS = 24,
    WIDE_TILES = WIDE_TILE_COLS * WIDE_TILE_ROWS,
    ACTIVE_TILES = GROUND_ACTIVE_TILES_X * GROUND_ACTIVE_TILES_Y
};

/* No grid here starts at (0, 0) and none is square, so a forgotten origin or a swapped axis fails.
 * SMALL straddles the world origin; WIDE (x -64..64 m, y -32..64 m) has room for two active rects
 * that do not touch. */
static const GroundRect SMALL_EXTENT = { -32, -16, 32, 64 };
static const GroundRect WIDE_EXTENT = { -256, -128, 256, 256 };
static const Vec2 SOUTH_WEST = { -32.0f, -8.0f }; /* a focus: active rect x -64..0, y -32..16 m */
static const Vec2 NORTH_EAST = { 32.0f, 40.0f };  /* a focus: active rect x 0..64, y 16..64 m */
static const GroundRect WATCHED_TILE = { -240, -96, -224, -80 }; /* awake with SOUTH_WEST only */

typedef struct { /* a layer that records its catch-ups, those of WATCHED_TILE apart */
    int32_t calls, watched_calls;
    float watched_elapsed_s;
} Recorder;

typedef struct { /* a layer that adds up the time each tile of WIDE_EXTENT has been given */
    double given_s[WIDE_TILES];
    int32_t strays; /* catch-ups of a rect that is not a tile of the grid */
} TileTimes;

typedef struct {
    SimClock clock;
    GroundGrid grid;
    float *plane; /* plane_at of each cell centre */
} SmallGrid;

typedef struct {
    SimClock clock; /* a step covers 0.25 s of calendar */
    GroundGrid grid;
    Recorder first, second; /* registered in this order */
} WatchedGrid;

typedef struct {
    SimClock clock;
    GroundGrid grid;
    TileTimes first, second;
} TimedGrid;

static bool small_setup(SmallGrid *fixture);
static void small_teardown(SmallGrid *fixture);
static bool watched_setup(WatchedGrid *fixture);
static void watched_teardown(WatchedGrid *fixture);
static bool timed_setup(TimedGrid *fixture);
static void timed_teardown(TimedGrid *fixture);
static void check_rect(GroundRect actual, GroundRect expected);
static double sample_plane(const SmallGrid *small, Vec2 pos);
static float plane_at(Vec2 pos);
static void recorder_catch_up(void *state, GroundRect tile_rect, float elapsed_calendar_s);
static void tile_times_catch_up(void *state, GroundRect tile_rect, float elapsed_calendar_s);
static void tile_times_step(TileTimes *times, const GroundGrid *grid, float dt_s);
static void step_at(WatchedGrid *watched, Vec2 focus, int32_t steps);
static void set_calendar_on_by(SimClock *clock, double seconds);
static uint32_t hash_after_a_walk(WatchedGrid *watched, Vec2 turn_at);

FIXTURE(SmallGrid, small_setup, small_teardown)
FIXTURE(WatchedGrid, watched_setup, watched_teardown)
FIXTURE(TimedGrid, timed_setup, timed_teardown)

TEST_F(SmallGrid, index_counts_cells_west_to_east_then_south_to_north) {
    int32_t expected = 0, out_of_order = 0;
    for (int32_t iy = SMALL_EXTENT.iy0; iy < SMALL_EXTENT.iy1; iy++) {
        for (int32_t ix = SMALL_EXTENT.ix0; ix < SMALL_EXTENT.ix1; ix++) {
            out_of_order += ground_index(&fixture->grid, ix, iy) != expected++;
        }
    }
    CHECK_INT(out_of_order, 0);
    CHECK_INT(fixture->grid.cols * fixture->grid.rows, expected);
}

TEST_F(SmallGrid, contains_ends_at_each_edge) {
    const GroundGrid *grid = &fixture->grid;
    CHECK(ground_contains(grid, -32, -16));
    CHECK(ground_contains(grid, 31, 63));
    CHECK(!ground_contains(grid, -33, 0));
    CHECK(!ground_contains(grid, 32, 0));
    CHECK(!ground_contains(grid, 0, -17));
    CHECK(!ground_contains(grid, 0, 64));
}

TEST(cell_of_floors_negative_positions_and_owns_its_west_and_south_edges) {
    const GroundCell at_origin = ground_cell_of((Vec2){ 0.0f, 0.0f });
    const GroundCell below_origin = ground_cell_of((Vec2){ -0.01f, -0.26f });
    const GroundCell on_an_edge = ground_cell_of((Vec2){ 1.25f, 0.24f });
    CHECK_INT(at_origin.ix, 0);
    CHECK_INT(at_origin.iy, 0);
    CHECK_INT(below_origin.ix, -1);
    CHECK_INT(below_origin.iy, -2);
    CHECK_INT(on_an_edge.ix, 5);
    CHECK_INT(on_an_edge.iy, 0);
}

TEST(cell_centre_is_in_metres_and_maps_back_to_its_cell) {
    const Vec2 centre = ground_cell_centre((GroundCell){ 2, -1 });
    CHECK_NEAR(centre.x, 0.625, EPS);
    CHECK_NEAR(centre.y, -0.125, EPS);
    int32_t lost = 0;
    for (int32_t i = -40; i <= 40; i++) {
        const GroundCell back = ground_cell_of(ground_cell_centre((GroundCell){ i, -i * 3 }));
        lost += back.ix != i || back.iy != -i * 3;
    }
    CHECK_INT(lost, 0);
}

TEST_F(SmallGrid, index_at_gives_the_cell_under_a_point_or_the_nearest_edge_cell) {
    const GroundGrid *grid = &fixture->grid;
    CHECK_INT(ground_index_at(grid, (Vec2){ 0.3f, -0.3f }), ground_index(grid, 1, -2));
    CHECK_INT(ground_index_at(grid, (Vec2){ -1e6f, 1e6f }), ground_index(grid, -32, 63));
    CHECK_INT(ground_index_at(grid, (Vec2){ 8.0f, -4.0f }), ground_index(grid, 31, -16));
}

TEST_F(SmallGrid, index_at_a_nan_or_infinite_point_is_on_the_grid) {
    /* NaN gives the first column, plus infinity the last row */
    CHECK_INT(ground_index_at(&fixture->grid, (Vec2){ NAN, INFINITY }),
              ground_index(&fixture->grid, -32, 63));
}

TEST(rect_covering_a_box_holds_every_cell_it_touches) {
    check_rect(ground_rect_covering((Vec2){ -0.3f, 0.1f }, (Vec2){ 0.6f, 0.2f }),
               (GroundRect){ -2, 0, 3, 1 });
    const Vec2 point = { 1.0f, 2.0f };
    check_rect(ground_rect_covering(point, point), (GroundRect){ 4, 8, 5, 9 });
}

TEST(rect_owns_its_west_and_south_edges_only) {
    const GroundRect rect = { -2, 0, 3, 1 };
    CHECK(ground_rect_contains(rect, (GroundCell){ -2, 0 }));
    CHECK(ground_rect_contains(rect, (GroundCell){ 2, 0 }));
    CHECK(!ground_rect_contains(rect, (GroundCell){ -3, 0 }));
    CHECK(!ground_rect_contains(rect, (GroundCell){ 3, 0 }));
    CHECK(!ground_rect_contains(rect, (GroundCell){ 2, -1 }));
    CHECK(!ground_rect_contains(rect, (GroundCell){ 2, 1 }));
}

TEST(active_rect_is_64_by_48_m_of_whole_tiles_centred_on_the_focus) {
    int32_t wrong_size = 0, off_the_tiles = 0;
    double worst_x_m = 0, worst_y_m = 0;
    for (float x = -70.0f; x < 70.0f; x += 0.37f) {
        const Vec2 focus = { x, x * 0.61f - 9.0f };
        const GroundRect rect = ground_active_rect(focus);
        wrong_size += rect.ix1 - rect.ix0 != 256 || rect.iy1 - rect.iy0 != 192;
        off_the_tiles += rect.ix0 % 16 != 0 || rect.iy0 % 16 != 0;
        worst_x_m = fmax(worst_x_m, fabs((double)focus.x - (rect.ix0 + rect.ix1) * 0.125));
        worst_y_m = fmax(worst_y_m, fabs((double)focus.y - (rect.iy0 + rect.iy1) * 0.125));
    }
    CHECK_INT(wrong_size, 0);
    CHECK_INT(off_the_tiles, 0);
    CHECK(worst_x_m <= HALF_TILE_M);
    CHECK(worst_y_m <= HALF_TILE_M);
}

TEST(active_rect_moves_one_tile_at_a_time) {
    int32_t jumps = 0, other_jumps = 0;
    GroundRect before = ground_active_rect((Vec2){ 0.0f, 0.0f });
    for (float x = 0.0f; x <= 16.0f; x += 0.125f) {
        const GroundRect now = ground_active_rect((Vec2){ x, 0.0f });
        jumps += now.ix0 - before.ix0 == GROUND_TILE_CELLS;
        other_jumps += now.ix0 != before.ix0 && now.ix0 - before.ix0 != GROUND_TILE_CELLS;
        before = now;
    }
    CHECK_INT(jumps, 4);
    CHECK_INT(other_jumps, 0);
}

TEST_F(SmallGrid, clip_keeps_the_part_that_the_grid_stores) {
    const GroundGrid *grid = &fixture->grid;
    check_rect(ground_clip(grid, (GroundRect){ -5, 3, 9, 40 }), (GroundRect){ -5, 3, 9, 40 });
    check_rect(ground_clip(grid, (GroundRect){ 20, 40, 50, 70 }), (GroundRect){ 20, 40, 32, 64 });
    check_rect(ground_clip(grid, (GroundRect){ -99, -99, -30, 0 }),
               (GroundRect){ -32, -16, -30, 0 });
}

/* no rows and no columns, at a cell that ground_index may be asked for */
TEST_F(SmallGrid, clip_of_a_rect_without_stored_cells_is_empty_at_index_0) {
    const GroundRect nothing = { -32, -16, -32, -16 };
    check_rect(ground_clip(&fixture->grid, (GroundRect){ 32, 0, 64, 16 }), nothing);
    check_rect(ground_clip(&fixture->grid, (GroundRect){ 4, 4, 4, 9 }), nothing);
    check_rect(ground_clip(&fixture->grid, (GroundRect){ 9, 9, 2, 2 }), nothing);
}

TEST_F(SmallGrid, bilinear_sample_of_a_plane_is_exact_between_centres) {
    double worst = 0;
    for (float x = -7.8f; x < 7.8f; x += 0.171f) { /* inside the outermost cell centres */
        const Vec2 pos = { x, x * 0.9f + 4.0f };
        worst = fmax(worst, fabs(sample_plane(fixture, pos) - (double)plane_at(pos)));
    }
    CHECK_NEAR(worst, 0, EPS);
    const Vec2 centre = ground_cell_centre((GroundCell){ 3, -7 });
    CHECK_NEAR(sample_plane(fixture, centre), plane_at(centre), 0);
}

TEST_F(SmallGrid, bilinear_sample_beyond_the_edge_continues_the_edge_value) {
    const double corner_ne = plane_at((Vec2){ 7.875f, 15.875f });
    const double corner_sw = plane_at((Vec2){ -7.875f, -3.875f });
    CHECK_NEAR(sample_plane(fixture, (Vec2){ 500.0f, 500.0f }), corner_ne, EPS);
    CHECK_NEAR(sample_plane(fixture, (Vec2){ -8.0f, -4.0f }), corner_sw, EPS);
    /* off the west edge only x is clamped */
    CHECK_NEAR(sample_plane(fixture, (Vec2){ -90.0f, 2.0f }), plane_at((Vec2){ -7.875f, 2.0f }),
               EPS);
}

TEST_F(SmallGrid, taps_of_a_far_or_undefined_point_are_edge_cells) {
    const GroundGrid *grid = &fixture->grid;
    const GroundTaps beyond = ground_taps(grid, (Vec2){ 500.0f, 500.0f });
    CHECK_INT(beyond.sw, ground_index(grid, 30, 62));
    CHECK_INT(beyond.ne, ground_index(grid, 31, 63));
    const GroundTaps undefined = ground_taps(grid, (Vec2){ NAN, -INFINITY });
    CHECK_INT(undefined.sw, ground_index(grid, -32, -16));
    CHECK_INT(undefined.ne, ground_index(grid, -31, -15));
}

TEST(u8_and_i8_fields_sample_like_the_same_floats) {
    const GroundTaps taps = { .sw = 0, .se = 1, .nw = 2, .ne = 3, .east = 0.3f, .north = 0.7f };
    const float as_f32[4] = { 0, 37, 74, 111 };
    const uint8_t as_u8[4] = { 0, 37, 74, 111 };
    const int8_t as_i8[4] = { 0, 37, 74, 111 };
    const int8_t negative[4] = { -100, -100, -100, -100 };
    const double expected = 0.3 * 37 + 0.7 * 74; /* the values rise by 37 east and 74 north */
    CHECK_NEAR(ground_sample_f32(as_f32, taps), expected, EPS);
    CHECK_NEAR(ground_sample_u8(as_u8, taps), expected, EPS);
    CHECK_NEAR(ground_sample_i8(as_i8, taps), expected, EPS);
    CHECK_NEAR(ground_sample_i8(negative, taps), -100, EPS);
}

TEST(init_refuses_an_extent_it_cannot_store) {
    GroundGrid grid;
    SimClock clock;
    clock_init(&clock);
    CHECK(!ground_init(&grid, (GroundRect){ 0, 0, 100, 64 }, &clock)); /* not whole tiles */
    CHECK(!ground_init(&grid, (GroundRect){ 8, 0, 72, 64 }, &clock));  /* off the tile corners */
    CHECK(!ground_init(&grid, (GroundRect){ 0, 0, 0, 64 }, &clock));   /* empty */
    CHECK(!ground_init(&grid, (GroundRect){ 0, 0, 1 << 20, 1 << 20 },
                       &clock)); /* more than an index */
    CHECK(
        !ground_init(&grid, (GroundRect){ 0, 0, 1 << 25, 16 }, &clock)); /* past a float's cells */
}

TEST_F(SmallGrid, new_field_is_zero_and_starts_on_a_cache_line) {
    uint16_t *field = ground_field_alloc(&fixture->grid, sizeof *field);
    REQUIRE(field != NULL);
    int32_t not_zero = 0;
    for (int32_t i = 0; i < fixture->grid.cols * fixture->grid.rows; i++) {
        not_zero += field[i] != 0;
    }
    CHECK_INT(not_zero, 0);
    CHECK_INT((uintptr_t)field % 64, 0);
    ground_field_free(field);
}

TEST_F(SmallGrid, layer_without_a_catch_up_is_refused) {
    CHECK(!ground_layer_register(&fixture->grid, (GroundLayer){ "no hook", NULL, NULL }));
}

TEST_F(SmallGrid, layers_register_up_to_the_limit_of_24) {
    Recorder recorder = { 0 };
    const GroundLayer layer = { "recorder", &recorder, recorder_catch_up };
    int32_t registered = 0;
    for (int32_t i = 0; i < 24; i++) {
        registered += ground_layer_register(&fixture->grid, layer);
    }
    CHECK_INT(registered, 24);
    CHECK(!ground_layer_register(&fixture->grid, layer));
}

TEST_F(WatchedGrid, woken_tile_is_caught_up_once_by_all_it_missed_in_every_layer) {
    step_at(fixture, SOUTH_WEST, 1);
    step_at(fixture, NORTH_EAST, ASLEEP_STEPS);
    CHECK_INT(fixture->first.watched_calls, 0); /* not while it sleeps */
    step_at(fixture, SOUTH_WEST, 3);
    CHECK_INT(fixture->first.watched_calls, 1);
    CHECK_NEAR(fixture->first.watched_elapsed_s, 150.0, ELAPSED_TOLERANCE_S);
    CHECK_INT(fixture->second.watched_calls, 1);
    CHECK_NEAR(fixture->second.watched_elapsed_s, 150.0, ELAPSED_TOLERANCE_S);
}

TEST_F(WatchedGrid, elapsed_is_calendar_time_however_it_passed) {
    step_at(fixture, SOUTH_WEST, 1);
    step_at(fixture, NORTH_EAST, 10);
    set_calendar_on_by(&fixture->clock, CLOCK_HOUR_S);
    clock_set_time_scale(&fixture->clock, 0);
    step_at(fixture, NORTH_EAST, 4); /* the calendar stands still */
    clock_set_time_scale(&fixture->clock, QUARTER_SECOND_STEPS);
    step_at(fixture, SOUTH_WEST, 1);
    CHECK_NEAR(fixture->first.watched_elapsed_s, 3602.5, ELAPSED_TOLERANCE_S);
}

TEST_F(WatchedGrid, calendar_set_forward_ages_an_awake_tile_too) {
    step_at(fixture, SOUTH_WEST, 5);
    set_calendar_on_by(&fixture->clock, CLOCK_HOUR_S);
    step_at(fixture, SOUTH_WEST, 5);
    CHECK_INT(fixture->first.watched_calls, 1);
    CHECK_NEAR(fixture->first.watched_elapsed_s, CLOCK_HOUR_S, ELAPSED_TOLERANCE_S);
}

/* no time passes with the jump itself, and none of the 10 s after it is lost */
TEST_F(WatchedGrid, sleeping_tile_counts_on_from_a_calendar_that_was_set_back) {
    step_at(fixture, SOUTH_WEST, 100);
    set_calendar_on_by(&fixture->clock, -CLOCK_HOUR_S);
    step_at(fixture, NORTH_EAST, 40);
    step_at(fixture, SOUTH_WEST, 1);
    CHECK_INT(fixture->first.watched_calls, 1);
    CHECK_NEAR(fixture->first.watched_elapsed_s, 10.0, ELAPSED_TOLERANCE_S);
}

TEST_F(WatchedGrid, calendar_set_back_while_a_tile_sleeps_owes_it_nothing) {
    step_at(fixture, SOUTH_WEST, 1);
    step_at(fixture, NORTH_EAST, 100);
    set_calendar_on_by(&fixture->clock, -CLOCK_HOUR_S);
    step_at(fixture, SOUTH_WEST, 5);
    CHECK_INT(fixture->first.watched_calls, 0);
}

TEST_F(WatchedGrid, calendar_set_back_owes_an_awake_tile_nothing) {
    step_at(fixture, SOUTH_WEST, 5);
    set_calendar_on_by(&fixture->clock, -CLOCK_HOUR_S);
    step_at(fixture, SOUTH_WEST, 5);
    CHECK_INT(fixture->first.calls, 0);
}

/* the start of a step is worked out from its end, so rounding must not look like a sleep */
TEST_F(WatchedGrid, awake_tile_is_never_caught_up_at_any_time_scale) {
    const float scales[] = {
        0.0f, 1.0f, 50.0f, CLOCK_TIME_SCALE_DEFAULT, 5e6f, CLOCK_TIME_SCALE_MAX
    };
    for (int32_t i = 0; i < (int32_t)(sizeof scales / sizeof scales[0]); i++) {
        clock_set_time_scale(&fixture->clock, scales[i]);
        step_at(fixture, SOUTH_WEST, ASLEEP_STEPS); /* at the largest scale also over new year */
        CHECK_INT(fixture->first.calls, 0);
    }
}

TEST_F(WatchedGrid, tile_never_visited_is_owed_the_time_since_the_start) {
    step_at(fixture, NORTH_EAST, 40);
    step_at(fixture, SOUTH_WEST, 1);
    CHECK_INT(fixture->first.watched_calls, 1);
    CHECK_NEAR(fixture->first.watched_elapsed_s, 10.0, ELAPSED_TOLERANCE_S);
    CHECK_INT(fixture->first.calls, ACTIVE_TILES);
}

TEST_F(WatchedGrid, write_catches_up_exactly_the_sleeping_tiles_it_touches) {
    const GroundRect box = { -230, -90, -222, -78 }; /* over the watched tile's north-east corner */
    step_at(fixture, SOUTH_WEST, 1);
    step_at(fixture, NORTH_EAST, 100);
    fixture->first.calls = 0; /* the tiles of the north-east rect woke too */
    check_rect(ground_prepare_write(&fixture->grid, box), box);
    CHECK_INT(fixture->first.calls, 4);
    CHECK_INT(fixture->first.watched_calls, 1);
    CHECK_NEAR(fixture->first.watched_elapsed_s, 25.0, ELAPSED_TOLERANCE_S);
    ground_prepare_write(&fixture->grid, box); /* a second write in the step finds them current */
    CHECK_INT(fixture->first.calls, 4);
}

TEST_F(WatchedGrid, tile_written_in_its_sleep_wakes_older_by_the_time_since_the_write) {
    step_at(fixture, SOUTH_WEST, 1);
    step_at(fixture, NORTH_EAST, 100);
    ground_prepare_write(&fixture->grid, WATCHED_TILE);
    step_at(fixture, NORTH_EAST, 7);
    step_at(fixture, SOUTH_WEST, 1);
    CHECK_INT(fixture->first.watched_calls, 2);
    CHECK_NEAR(fixture->first.watched_elapsed_s, 1.75, ELAPSED_TOLERANCE_S);
}

TEST_F(WatchedGrid, write_to_awake_or_missing_ground_catches_nothing_up) {
    step_at(fixture, SOUTH_WEST, 5);
    check_rect(ground_prepare_write(&fixture->grid, WATCHED_TILE), WATCHED_TILE);
    check_rect(ground_prepare_write(&fixture->grid, (GroundRect){ 256, 0, 300, 40 }),
               (GroundRect){ -256, -128, -256, -128 });
    CHECK_INT(fixture->first.calls, 0);
}

/* The rule behind the wake-ups: steps while awake + catch-ups = the calendar, for each tile and
 * each layer, on any path. The walk crosses the grid and its edges; writes land on the way. */
TEST_F(TimedGrid, every_tile_is_given_all_the_time_on_any_walk) {
    SimClock *clock = &fixture->clock;
    const double start_day = clock_calendar_day(clock);
    for (int32_t step = 0; step < WALK_STEPS; step++) {
        const float turn = (float)step * 0.05f;
        const Vec2 focus = { 70.0f * sinf(turn), 16.0f + 60.0f * cosf(turn * 0.7f) };
        clock_set_time_scale(clock, (float)(step % 3) * CLOCK_TIME_SCALE_DEFAULT);
        clock_step(clock);
        ground_step(&fixture->grid, focus, clock);
        tile_times_step(&fixture->first, &fixture->grid, clock_calendar_dt_s(clock));
        tile_times_step(&fixture->second, &fixture->grid, clock_calendar_dt_s(clock));
        const int32_t ix = step * 37 % 512 - 256;
        ground_prepare_write(&fixture->grid, (GroundRect){ ix, -ix / 2, ix + 5, 9 - ix / 2 });
    }
    ground_prepare_write(&fixture->grid, ground_bounds(&fixture->grid));
    const double all_of_it_s = (clock_calendar_day(clock) - start_day) * CLOCK_DAY_S;
    CHECK_NEAR(all_of_it_s, WALK_STEPS, ELAPSED_TOLERANCE_S); /* a second a step on average */
    double worst_first_s = 0, worst_second_s = 0;
    for (int32_t tile = 0; tile < WIDE_TILES; tile++) {
        worst_first_s = fmax(worst_first_s, fabs(fixture->first.given_s[tile] - all_of_it_s));
        worst_second_s = fmax(worst_second_s, fabs(fixture->second.given_s[tile] - all_of_it_s));
    }
    CHECK_NEAR(worst_first_s, 0, ELAPSED_TOLERANCE_S);
    CHECK_NEAR(worst_second_s, 0, ELAPSED_TOLERANCE_S);
    CHECK_INT(fixture->first.strays + fixture->second.strays, 0);
}

TEST_F(WatchedGrid, focus_off_the_grid_wakes_nothing) {
    step_at(fixture, (Vec2){ -500.0f, 900.0f }, 5);
    CHECK_INT(fixture->first.calls, 0);
}

TEST_F(WatchedGrid, focus_on_the_grid_corner_wakes_the_stored_quarter) {
    step_at(fixture, (Vec2){ 500.0f, 900.0f }, 5);
    step_at(fixture, (Vec2){ -64.0f, -32.0f }, 1);
    CHECK_INT(fixture->first.calls, ACTIVE_TILES / 4);
}

TEST_F(WatchedGrid, hash_after_a_walk_is_the_recorded_one) {
    CHECK_GOLDEN("walk_north_east_and_back", hash_after_a_walk(fixture, NORTH_EAST));
}

TEST_F(WatchedGrid, hash_depends_on_the_path) {
    const uint32_t north_east = hash_after_a_walk(fixture, NORTH_EAST);
    watched_teardown(fixture);
    REQUIRE(watched_setup(fixture));
    CHECK(hash_after_a_walk(fixture, (Vec2){ 32.0f, -8.0f }) != north_east);
}

TEST_F(WatchedGrid, hash_covers_the_active_rect_the_calendar_and_every_tile_clock) {
    GroundGrid *grid = &fixture->grid;
    const uint32_t untouched = ground_hash(grid);
    grid->active.ix1++;
    CHECK(ground_hash(grid) != untouched);
    grid->active.ix1--;
    grid->calendar_day += 1;
    CHECK(ground_hash(grid) != untouched);
    grid->calendar_day -= 1;
    CHECK_INT(ground_hash(grid), untouched);
    grid->tile_current_day[WIDE_TILES - 1] += 1;
    CHECK(ground_hash(grid) != untouched);
}

static bool small_setup(SmallGrid *fixture) {
    clock_init(&fixture->clock);
    if (!ground_init(&fixture->grid, SMALL_EXTENT, &fixture->clock)) {
        return false;
    }
    fixture->plane = ground_field_alloc(&fixture->grid, sizeof *fixture->plane);
    if (!fixture->plane) {
        return false;
    }
    int32_t index = 0;
    for (int32_t iy = SMALL_EXTENT.iy0; iy < SMALL_EXTENT.iy1; iy++) {
        for (int32_t ix = SMALL_EXTENT.ix0; ix < SMALL_EXTENT.ix1; ix++) {
            fixture->plane[index++] = plane_at(ground_cell_centre((GroundCell){ ix, iy }));
        }
    }
    return true;
}

static void small_teardown(SmallGrid *fixture) {
    ground_field_free(fixture->plane);
    ground_shutdown(&fixture->grid);
}

static bool watched_setup(WatchedGrid *fixture) {
    const GroundLayer first = { "first", &fixture->first, recorder_catch_up };
    const GroundLayer second = { "second", &fixture->second, recorder_catch_up };
    clock_init(&fixture->clock);
    clock_set_time_scale(&fixture->clock, QUARTER_SECOND_STEPS);
    return ground_init(&fixture->grid, WIDE_EXTENT, &fixture->clock) &&
           ground_layer_register(&fixture->grid, first) &&
           ground_layer_register(&fixture->grid, second);
}

static void watched_teardown(WatchedGrid *fixture) {
    ground_shutdown(&fixture->grid);
}

static bool timed_setup(TimedGrid *fixture) {
    const GroundLayer first = { "first", &fixture->first, tile_times_catch_up };
    const GroundLayer second = { "second", &fixture->second, tile_times_catch_up };
    clock_init(&fixture->clock);
    return ground_init(&fixture->grid, WIDE_EXTENT, &fixture->clock) &&
           ground_layer_register(&fixture->grid, first) &&
           ground_layer_register(&fixture->grid, second);
}

static void timed_teardown(TimedGrid *fixture) {
    ground_shutdown(&fixture->grid);
}

static void check_rect(GroundRect actual, GroundRect expected) {
    CHECK_INT(actual.ix0, expected.ix0);
    CHECK_INT(actual.iy0, expected.iy0);
    CHECK_INT(actual.ix1, expected.ix1);
    CHECK_INT(actual.iy1, expected.iy1);
}

static double sample_plane(const SmallGrid *small, Vec2 pos) {
    return ground_sample_f32(small->plane, ground_taps(&small->grid, pos));
}

static float plane_at(Vec2 pos) {
    return 2.0f * pos.x - 3.0f * pos.y + 5.0f;
}

static void recorder_catch_up(void *state, GroundRect tile_rect, float elapsed_calendar_s) {
    Recorder *recorder = state;
    recorder->calls++;
    if (tile_rect.ix0 == WATCHED_TILE.ix0 && tile_rect.iy0 == WATCHED_TILE.iy0 &&
        tile_rect.ix1 == WATCHED_TILE.ix1 && tile_rect.iy1 == WATCHED_TILE.iy1) {
        recorder->watched_calls++;
        recorder->watched_elapsed_s = elapsed_calendar_s;
    }
}

static void tile_times_catch_up(void *state, GroundRect tile_rect, float elapsed_calendar_s) {
    TileTimes *times = state;
    const int32_t tx = (tile_rect.ix0 + 256) / 16, ty = (tile_rect.iy0 + 128) / 16;
    if (tile_rect.ix0 < -256 || tx >= WIDE_TILE_COLS || tile_rect.iy0 < -128 ||
        ty >= WIDE_TILE_ROWS) {
        times->strays++;
        return;
    }
    times->given_s[tx + ty * WIDE_TILE_COLS] += (double)elapsed_calendar_s;
}

/* what a system does in a step: the time passes on every awake tile */
static void tile_times_step(TileTimes *times, const GroundGrid *grid, float dt_s) {
    const GroundRect awake = ground_clip(grid, grid->active);
    for (int32_t iy = awake.iy0; iy < awake.iy1; iy += GROUND_TILE_CELLS) {
        for (int32_t ix = awake.ix0; ix < awake.ix1; ix += GROUND_TILE_CELLS) {
            tile_times_catch_up(times, (GroundRect){ ix, iy, ix, iy }, dt_s);
        }
    }
}

static void step_at(WatchedGrid *watched, Vec2 focus, int32_t steps) {
    for (int32_t i = 0; i < steps; i++) {
        clock_step(&watched->clock);
        ground_step(&watched->grid, focus, &watched->clock);
    }
}

static void set_calendar_on_by(SimClock *clock, double seconds) {
    clock_set_calendar(clock, clock->day_of_year, clock->day_s + seconds);
}

static uint32_t hash_after_a_walk(WatchedGrid *watched, Vec2 turn_at) {
    step_at(watched, SOUTH_WEST, 30);
    step_at(watched, turn_at, 30);
    step_at(watched, SOUTH_WEST, 30);
    return ground_hash(&watched->grid);
}
