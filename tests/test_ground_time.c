#include <math.h>

#include "check.h"

#include "ground.h"
#include "ground_fixture.h"

#define ELAPSED_TOLERANCE_S 1e-4 /* of a day number turned back into seconds */
#define ASLEEP_STEPS 600
#define WALK_STEPS 600 /* a multiple of 3 */

typedef struct { /* a layer that adds up the time each tile of WIDE_EXTENT has been given */
    double given_s[WIDE_TILES];
    int32_t strays; /* catch-ups of a rect that is not a tile of the grid */
} TileTimes;

typedef struct {
    SimClock clock;
    GroundGrid grid;
    TileTimes first, second;
} TimedGrid;

static bool timed_setup(TimedGrid *fixture);
static void timed_teardown(TimedGrid *fixture);
static void tile_times_catch_up(void *state, GroundRect tile_rect, float elapsed_calendar_s);
static void tile_times_step(TileTimes *times, const GroundGrid *grid, float dt_s);
static void set_calendar_on_by(SimClock *clock, double seconds);

FIXTURE(WatchedGrid, watched_setup, watched_teardown)
FIXTURE(TimedGrid, timed_setup, timed_teardown)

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

static void set_calendar_on_by(SimClock *clock, double seconds) {
    clock_set_calendar(clock, clock->day_of_year, clock->day_s + seconds);
}
