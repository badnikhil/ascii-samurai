/* ground_fixture: what the tests of ground share: test_ground.c, test_ground_time.c. */
#ifndef GROUND_FIXTURE_H
#define GROUND_FIXTURE_H
#include <math.h>

#include "check.h"

#include "ground.h"

#define QUARTER_SECOND_STEPS 15.0f /* the time scale at which a step covers 0.25 s of calendar */

enum {
    WIDE_TILE_COLS = 32,
    WIDE_TILE_ROWS = 24,
    WIDE_TILES = WIDE_TILE_COLS * WIDE_TILE_ROWS,
    ACTIVE_TILES = GROUND_ACTIVE_TILES_X * GROUND_ACTIVE_TILES_Y
};

static const GroundRect WIDE_EXTENT = { -256, -128, 256, 256 };

static const Vec2 SOUTH_WEST = { -32.0f, -8.0f }; /* a focus: active rect x -64..0, y -32..16 m */

static const Vec2 NORTH_EAST = { 32.0f, 40.0f }; /* a focus: active rect x 0..64, y 16..64 m */

static const GroundRect WATCHED_TILE = { -240, -96, -224, -80 }; /* awake with SOUTH_WEST only */

typedef struct { /* a layer that records its catch-ups, those of WATCHED_TILE apart */
    int32_t calls, watched_calls;
    float watched_elapsed_s;
} Recorder;

typedef struct {
    SimClock clock; /* a step covers 0.25 s of calendar */
    GroundGrid grid;
    Recorder first, second; /* registered in this order */
} WatchedGrid;

static inline bool watched_setup(WatchedGrid *fixture);
static inline void watched_teardown(WatchedGrid *fixture);
static inline void check_rect(GroundRect actual, GroundRect expected);
static inline void recorder_catch_up(void *state, GroundRect tile_rect, float elapsed_calendar_s);
static inline void step_at(WatchedGrid *watched, Vec2 focus, int32_t steps);

static inline bool watched_setup(WatchedGrid *fixture) {
    const GroundLayer first = { "first", &fixture->first, recorder_catch_up };
    const GroundLayer second = { "second", &fixture->second, recorder_catch_up };
    clock_init(&fixture->clock);
    clock_set_time_scale(&fixture->clock, QUARTER_SECOND_STEPS);
    return ground_init(&fixture->grid, WIDE_EXTENT, &fixture->clock) &&
           ground_layer_register(&fixture->grid, first) &&
           ground_layer_register(&fixture->grid, second);
}

static inline void watched_teardown(WatchedGrid *fixture) {
    ground_shutdown(&fixture->grid);
}

static inline void check_rect(GroundRect actual, GroundRect expected) {
    CHECK_INT(actual.ix0, expected.ix0);
    CHECK_INT(actual.iy0, expected.iy0);
    CHECK_INT(actual.ix1, expected.ix1);
    CHECK_INT(actual.iy1, expected.iy1);
}

static inline void recorder_catch_up(void *state, GroundRect tile_rect, float elapsed_calendar_s) {
    Recorder *recorder = state;
    recorder->calls++;
    if (tile_rect.ix0 == WATCHED_TILE.ix0 && tile_rect.iy0 == WATCHED_TILE.iy0 &&
        tile_rect.ix1 == WATCHED_TILE.ix1 && tile_rect.iy1 == WATCHED_TILE.iy1) {
        recorder->watched_calls++;
        recorder->watched_elapsed_s = elapsed_calendar_s;
    }
}

static inline void step_at(WatchedGrid *watched, Vec2 focus, int32_t steps) {
    for (int32_t i = 0; i < steps; i++) {
        clock_step(&watched->clock);
        ground_step(&watched->grid, focus, &watched->clock);
    }
}
#endif
