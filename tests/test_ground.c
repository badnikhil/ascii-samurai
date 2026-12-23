#include "selftest.h"

#include <math.h>
#include <stdio.h>

#include "check.h"
#include "ground.h"

#define EPS 1e-4f
#define CENTRE_LIMIT_M 2.001f /* half a tile, and the float rounding of the focus at its edge */
#define ASLEEP_STEPS 600
#define WALK_STEPS 600   /* a multiple of 3 */
#define EXACT_DT_S 0.25f /* a power of two, so sums of it are exact */

/* x -64..64 m, y -32..64 m: room for two active rects that do not touch */
static const GroundRect WIDE_EXTENT = { -256, -128, 256, 256 };
static const GroundRect OFFSET_EXTENT = { -32, -16, 32, 48 }; /* straddles the world origin */
static const Vec2 FOCUS_SOUTH_WEST = { -32.0f, -8.0f }; /* active rect x -64..0, y -32..16 m */
static const Vec2 FOCUS_NORTH_EAST = { 32.0f, 40.0f };  /* active rect x 0..64, y 16..64 m */
static const GroundRect WATCHED_TILE = { -240, -96, -224, -80 }; /* in the south-west rect only */

enum { WIDE_TILE_COLS = 32, WIDE_TILE_ROWS = 24, WIDE_TILES = WIDE_TILE_COLS * WIDE_TILE_ROWS };

typedef struct { /* a layer that records the catch-ups of one tile */
    GroundRect watched;
    int32_t calls, watched_calls;
    float watched_elapsed_s;
} Recorder;

typedef struct { /* a layer that adds up the time each tile of WIDE_EXTENT has been given */
    double given_s[WIDE_TILES];
    int32_t strays; /* catch-ups of a rect that is not a tile of the grid */
} TileTimes;

static int32_t test_index_is_a_row_major_bijection(void);
static int32_t test_floor_matches_floorf(void);
static int32_t test_cell_of_and_centre_round_trip(void);
static int32_t test_index_at_clamps_to_the_edge_cell(void);
static int32_t test_rect_covering_holds_both_corners(void);
static int32_t test_active_rect_is_centred_on_the_focus(void);
static int32_t test_active_rect_moves_one_tile_at_a_time(void);
static int32_t test_clip_keeps_the_stored_part(void);
static int32_t test_clip_off_the_grid_is_empty(void);
static int32_t test_bilinear_reproduces_a_plane(void);
static int32_t test_bilinear_clamps_to_the_edge(void);
static int32_t test_sample_types_agree(void);
static int32_t test_init_rejects_a_bad_extent(void);
static int32_t test_field_is_zeroed_and_aligned(void);
static int32_t test_layer_limit(void);
static int32_t test_active_tile_gets_no_catch_up(void);
static int32_t test_sleeping_tile_is_caught_up_once(void);
static int32_t test_catch_up_sums_changing_steps(void);
static int32_t test_unvisited_tile_is_owed_the_time_since_start(void);
static int32_t test_write_brings_a_sleeping_tile_up_to_date(void);
static int32_t test_write_to_awake_or_missing_ground_catches_nothing_up(void);
static int32_t test_every_tile_is_given_all_the_time(void);
static int32_t test_focus_off_the_grid_wakes_nothing(void);
static int32_t test_hash_is_repeatable_and_sees_the_path(void);
static bool same_rect(GroundRect a, GroundRect b);
static void fill_plane(const GroundGrid *grid, float *field);
static float plane_at(Vec2 pos);
static void recorder_catch_up(void *state, GroundRect tile_rect, float elapsed_calendar_s);
static void tile_times_catch_up(void *state, GroundRect tile_rect, float elapsed_calendar_s);
static void tile_times_step(TileTimes *times, const GroundGrid *grid, float dt_s);
static void step_at(GroundGrid *grid, Vec2 focus, int32_t steps, float dt_s);
static uint32_t hash_after_walk(Vec2 turn_at);

int32_t test_ground_run(void) {
    return test_index_is_a_row_major_bijection() + test_floor_matches_floorf() +
           test_cell_of_and_centre_round_trip() + test_index_at_clamps_to_the_edge_cell() +
           test_rect_covering_holds_both_corners() + test_active_rect_is_centred_on_the_focus() +
           test_active_rect_moves_one_tile_at_a_time() + test_clip_keeps_the_stored_part() +
           test_clip_off_the_grid_is_empty() + test_bilinear_reproduces_a_plane() +
           test_bilinear_clamps_to_the_edge() + test_sample_types_agree() +
           test_init_rejects_a_bad_extent() + test_field_is_zeroed_and_aligned() +
           test_layer_limit() + test_active_tile_gets_no_catch_up() +
           test_sleeping_tile_is_caught_up_once() + test_catch_up_sums_changing_steps() +
           test_unvisited_tile_is_owed_the_time_since_start() +
           test_write_brings_a_sleeping_tile_up_to_date() +
           test_write_to_awake_or_missing_ground_catches_nothing_up() +
           test_every_tile_is_given_all_the_time() + test_focus_off_the_grid_wakes_nothing() +
           test_hash_is_repeatable_and_sees_the_path();
}

static int32_t test_index_is_a_row_major_bijection(void) {
    int32_t failures = 0;
    GroundGrid grid;
    if (!ground_init(&grid, OFFSET_EXTENT)) {
        CHECK(false, "ground_init");
        return failures;
    }
    int32_t expected = 0;
    bool in_order = true;
    for (int32_t iy = OFFSET_EXTENT.iy0; iy < OFFSET_EXTENT.iy1; iy++) {
        for (int32_t ix = OFFSET_EXTENT.ix0; ix < OFFSET_EXTENT.ix1; ix++) {
            in_order = in_order && ground_index(&grid, ix, iy) == expected++;
        }
    }
    CHECK(in_order, "walking west to east, south to north visits index 0, 1, 2, ...");
    CHECK(expected == grid.cols * grid.rows, "every index is used once");
    CHECK(ground_contains(&grid, -32, -16) && ground_contains(&grid, 31, 47), "corners are inside");
    CHECK(!ground_contains(&grid, -33, 0) && !ground_contains(&grid, 32, 0) &&
              !ground_contains(&grid, 0, -17) && !ground_contains(&grid, 0, 48),
          "one cell beyond each edge is outside");
    ground_shutdown(&grid);
    return failures;
}

static int32_t test_floor_matches_floorf(void) {
    int32_t failures = 0;
    bool same = true;
    for (float v = -70.0f; v <= 70.0f; v += 0.0625f) { /* exact steps: hits every integer */
        same = same && ground_floor(v) == (int32_t)floorf(v);
    }
    CHECK(same, "ground_floor equals floorf on both sides of zero and on integers");
    CHECK(ground_floor(-0.0f) == 0 && ground_floor(-1e-6f) == -1, "just below zero is cell -1");
    return failures;
}

static int32_t test_cell_of_and_centre_round_trip(void) {
    int32_t failures = 0;
    GroundCell at_origin = ground_cell_of((Vec2){ 0.0f, 0.0f });
    GroundCell below_origin = ground_cell_of((Vec2){ -0.01f, -0.26f });
    GroundCell on_an_edge = ground_cell_of((Vec2){ 1.25f, 0.24f });
    CHECK(at_origin.ix == 0 && at_origin.iy == 0, "the origin is the corner of cell (0, 0)");
    CHECK(below_origin.ix == -1 && below_origin.iy == -2, "negative positions floor, not truncate");
    CHECK(on_an_edge.ix == 5 && on_an_edge.iy == 0, "a cell owns its west and south edges");
    bool round_trips = true;
    for (int32_t i = -40; i <= 40; i++) {
        GroundCell cell = { i, -i * 3 };
        GroundCell back = ground_cell_of(ground_cell_centre(cell));
        round_trips = round_trips && back.ix == cell.ix && back.iy == cell.iy;
    }
    CHECK(round_trips, "the centre of a cell maps back to that cell");
    Vec2 centre = ground_cell_centre((GroundCell){ 2, -1 });
    CHECK(fabsf(centre.x - 0.625f) < EPS && fabsf(centre.y + 0.125f) < EPS, "centre in metres");
    return failures;
}

static int32_t test_index_at_clamps_to_the_edge_cell(void) {
    int32_t failures = 0;
    GroundGrid grid;
    if (!ground_init(&grid, OFFSET_EXTENT)) {
        CHECK(false, "ground_init");
        return failures;
    }
    CHECK(ground_index_at(&grid, (Vec2){ 0.3f, -0.3f }) == ground_index(&grid, 1, -2),
          "a position on the grid gives the cell under it");
    CHECK(ground_index_at(&grid, (Vec2){ -1e6f, 1e6f }) == ground_index(&grid, -32, 47),
          "far north-west gives the north-west corner cell");
    CHECK(ground_index_at(&grid, (Vec2){ 8.0f, -4.0f }) == ground_index(&grid, 31, -16),
          "the east and south limits give the last and first cells");
    int32_t at_nan = ground_index_at(&grid, (Vec2){ NAN, INFINITY });
    CHECK(at_nan >= 0 && at_nan < grid.cols * grid.rows, "NaN and infinity stay on the grid");
    ground_shutdown(&grid);
    return failures;
}

static int32_t test_rect_covering_holds_both_corners(void) {
    int32_t failures = 0;
    GroundRect rect = ground_rect_covering((Vec2){ -0.3f, 0.1f }, (Vec2){ 0.6f, 0.2f });
    CHECK(rect.ix0 == -2 && rect.ix1 == 3 && rect.iy0 == 0 && rect.iy1 == 1,
          "the box -0.3..0.6 m by 0.1..0.2 m touches cells -2..2 by 0");
    GroundRect point = ground_rect_covering((Vec2){ 1.0f, 1.0f }, (Vec2){ 1.0f, 1.0f });
    CHECK(point.ix1 - point.ix0 == 1 && point.iy1 - point.iy0 == 1, "a point touches one cell");
    CHECK(ground_rect_contains(rect, (GroundCell){ -2, 0 }) &&
              ground_rect_contains(rect, (GroundCell){ 2, 0 }) &&
              !ground_rect_contains(rect, (GroundCell){ 3, 0 }) &&
              !ground_rect_contains(rect, (GroundCell){ 2, 1 }),
          "a rect owns its west and south edges, not its east and north ones");
    return failures;
}

static int32_t test_active_rect_is_centred_on_the_focus(void) {
    int32_t failures = 0;
    bool fixed_size = true, tile_aligned = true, centred = true;
    for (float x = -70.0f; x < 70.0f; x += 0.37f) {
        Vec2 focus = { x, x * 0.61f - 9.0f };
        GroundRect rect = ground_active_rect(focus);
        fixed_size = fixed_size && rect.ix1 - rect.ix0 == GROUND_ACTIVE_COLS &&
                     rect.iy1 - rect.iy0 == GROUND_ACTIVE_ROWS;
        tile_aligned =
            tile_aligned && rect.ix0 % GROUND_TILE_CELLS == 0 && rect.iy0 % GROUND_TILE_CELLS == 0;
        const float centre_x_m = (float)(rect.ix0 + rect.ix1) * 0.5f * GROUND_CELL_M;
        const float centre_y_m = (float)(rect.iy0 + rect.iy1) * 0.5f * GROUND_CELL_M;
        centred = centred && fabsf(focus.x - centre_x_m) <= CENTRE_LIMIT_M &&
                  fabsf(focus.y - centre_y_m) <= CENTRE_LIMIT_M;
    }
    CHECK(fixed_size, "the active rect is always 256 x 192 cells");
    CHECK(tile_aligned, "the active rect starts on a tile corner");
    CHECK(centred, "the focus is within half a tile of the centre, so 22 m or more inside");
    return failures;
}

static int32_t test_active_rect_moves_one_tile_at_a_time(void) {
    int32_t failures = 0;
    int32_t jumps = 0;
    bool whole_tiles = true;
    GroundRect before = ground_active_rect((Vec2){ 0.0f, 0.0f });
    for (float x = 0.0f; x <= 16.0f; x += 0.125f) {
        GroundRect now = ground_active_rect((Vec2){ x, 0.0f });
        if (now.ix0 != before.ix0) {
            jumps++;
            whole_tiles = whole_tiles && now.ix0 - before.ix0 == GROUND_TILE_CELLS;
        }
        before = now;
    }
    CHECK(jumps == 4 && whole_tiles, "walking 16 m east moves the rect by 4 m four times");
    return failures;
}

static int32_t test_clip_keeps_the_stored_part(void) {
    int32_t failures = 0;
    GroundGrid grid;
    if (!ground_init(&grid, OFFSET_EXTENT)) {
        CHECK(false, "ground_init");
        return failures;
    }
    CHECK(same_rect(ground_clip(&grid, (GroundRect){ -5, 3, 9, 40 }), (GroundRect){ -5, 3, 9, 40 }),
          "a rect inside the grid is kept as it is");
    CHECK(same_rect(ground_clip(&grid, (GroundRect){ 20, 40, 50, 60 }),
                    (GroundRect){ 20, 40, 32, 48 }),
          "a rect over the north-east corner loses what is beyond it");
    CHECK(same_rect(ground_clip(&grid, (GroundRect){ -99, -99, -30, 0 }),
                    (GroundRect){ -32, -16, -30, 0 }),
          "a rect over the south-west corner loses what is beyond it");
    ground_shutdown(&grid);
    return failures;
}

static int32_t test_clip_off_the_grid_is_empty(void) {
    int32_t failures = 0;
    GroundGrid grid;
    if (!ground_init(&grid, OFFSET_EXTENT)) {
        CHECK(false, "ground_init");
        return failures;
    }
    const GroundRect nothing = { -32, -16, -32, -16 }; /* no rows and no columns, at index 0 */
    CHECK(same_rect(ground_clip(&grid, (GroundRect){ 32, 0, 64, 16 }), nothing), "beside the grid");
    CHECK(same_rect(ground_clip(&grid, (GroundRect){ 4, 4, 4, 9 }), nothing), "no width");
    CHECK(same_rect(ground_clip(&grid, (GroundRect){ 9, 9, 2, 2 }), nothing), "inverted");
    ground_shutdown(&grid);
    return failures;
}

static int32_t test_bilinear_reproduces_a_plane(void) {
    int32_t failures = 0;
    GroundGrid grid;
    if (!ground_init(&grid, OFFSET_EXTENT)) {
        CHECK(false, "ground_init");
        return failures;
    }
    float *field = ground_field_alloc(&grid, sizeof *field);
    if (!field) {
        CHECK(false, "ground_field_alloc");
        ground_shutdown(&grid);
        return failures;
    }
    fill_plane(&grid, field);
    float worst = 0.0f;
    for (float x = -7.8f; x < 7.8f; x += 0.171f) { /* inside the outermost cell centres */
        Vec2 pos = { x, x * 0.9f + 4.0f };
        worst =
            fmaxf(worst, fabsf(ground_sample_f32(field, ground_taps(&grid, pos)) - plane_at(pos)));
    }
    CHECK(worst < EPS, "a field that is linear in x and y is sampled exactly between centres");
    Vec2 centre = ground_cell_centre((GroundCell){ 3, -7 });
    CHECK(ground_sample_f32(field, ground_taps(&grid, centre)) == field[ground_index(&grid, 3, -7)],
          "at a cell centre the sample is that cell's value");
    ground_field_free(field);
    ground_shutdown(&grid);
    return failures;
}

static int32_t test_bilinear_clamps_to_the_edge(void) {
    int32_t failures = 0;
    GroundGrid grid;
    if (!ground_init(&grid, OFFSET_EXTENT)) {
        CHECK(false, "ground_init");
        return failures;
    }
    float *field = ground_field_alloc(&grid, sizeof *field);
    if (!field) {
        CHECK(false, "ground_field_alloc");
        ground_shutdown(&grid);
        return failures;
    }
    fill_plane(&grid, field);
    float corner_ne = field[ground_index(&grid, 31, 47)],
          corner_sw = field[ground_index(&grid, -32, -16)];
    CHECK(fabsf(ground_sample_f32(field, ground_taps(&grid, (Vec2){ 500.0f, 500.0f })) -
                corner_ne) < EPS,
          "beyond the north-east corner the corner value continues");
    CHECK(fabsf(ground_sample_f32(field, ground_taps(&grid, (Vec2){ -8.0f, -4.0f })) - corner_sw) <
              EPS,
          "the half cell outside the first centre has the edge value");
    Vec2 west_of_grid = { -90.0f, 2.0f }, on_west_centre = { -7.875f, 2.0f };
    CHECK(fabsf(ground_sample_f32(field, ground_taps(&grid, west_of_grid)) -
                ground_sample_f32(field, ground_taps(&grid, on_west_centre))) < EPS,
          "off the west edge only x is clamped");
    GroundTaps beyond = ground_taps(&grid, (Vec2){ 500.0f, 500.0f });
    CHECK(beyond.sw == ground_index(&grid, 30, 46) && beyond.ne == ground_index(&grid, 31, 47),
          "the taps of a point beyond the corner are the last two cells of each axis");
    GroundTaps taps = ground_taps(&grid, (Vec2){ NAN, -INFINITY });
    CHECK(taps.sw == ground_index(&grid, -32, -16) && taps.ne == ground_index(&grid, -31, -15),
          "NaN and minus infinity give the first cells, not a wild index");
    ground_field_free(field);
    ground_shutdown(&grid);
    return failures;
}

static int32_t test_sample_types_agree(void) {
    int32_t failures = 0;
    GroundGrid grid;
    if (!ground_init(&grid, (GroundRect){ 0, 0, 16, 16 })) {
        CHECK(false, "ground_init");
        return failures;
    }
    float as_f32[16 * 16];
    uint8_t as_u8[16 * 16];
    int8_t as_i8[16 * 16];
    for (int32_t i = 0; i < 16 * 16; i++) {
        as_u8[i] = (uint8_t)((i * 37) % 120);
        as_i8[i] = (int8_t)as_u8[i];
        as_f32[i] = (float)as_u8[i];
    }
    GroundTaps taps = ground_taps(&grid, (Vec2){ 1.7f, 2.3f });
    float expected = ground_sample_f32(as_f32, taps);
    CHECK(ground_sample_u8(as_u8, taps) == expected, "a u8 field samples like the same floats");
    CHECK(ground_sample_i8(as_i8, taps) == expected, "an i8 field samples like the same floats");
    as_i8[taps.sw] = as_i8[taps.se] = as_i8[taps.nw] = as_i8[taps.ne] = -100;
    CHECK(ground_sample_i8(as_i8, taps) == -100.0f, "negative i8 values keep their sign");
    ground_shutdown(&grid);
    return failures;
}

static int32_t test_init_rejects_a_bad_extent(void) {
    int32_t failures = 0;
    GroundGrid grid;
    puts("  (the five \"ground: extent\" lines are the rejections under test)");
    CHECK(!ground_init(&grid, (GroundRect){ 0, 0, 100, 64 }), "a width that is not whole tiles");
    CHECK(!ground_init(&grid, (GroundRect){ 8, 0, 72, 64 }), "an origin off the tile corners");
    CHECK(!ground_init(&grid, (GroundRect){ 0, 0, 0, 64 }), "an empty extent");
    CHECK(!ground_init(&grid, (GroundRect){ 0, 0, 1 << 20, 1 << 20 }), "more cells than an index");
    CHECK(!ground_init(&grid, (GroundRect){ 0, 0, 1 << 25, 16 }), "an axis past a float's cells");
    return failures;
}

static int32_t test_field_is_zeroed_and_aligned(void) {
    int32_t failures = 0;
    GroundGrid grid;
    if (!ground_init(&grid, OFFSET_EXTENT)) {
        CHECK(false, "ground_init");
        return failures;
    }
    uint16_t *field = ground_field_alloc(&grid, sizeof *field);
    CHECK(field != NULL, "ground_field_alloc");
    if (field) {
        bool zeroed = true;
        for (int32_t i = 0; i < grid.cols * grid.rows; i++) {
            zeroed = zeroed && field[i] == 0;
        }
        CHECK(zeroed, "a new field is all zero");
        CHECK((uintptr_t)field % GROUND_FIELD_ALIGN_BYTES == 0, "a field starts on a cache line");
    }
    ground_field_free(field);
    ground_shutdown(&grid);
    return failures;
}

static int32_t test_layer_limit(void) {
    int32_t failures = 0;
    GroundGrid grid;
    Recorder recorder = { 0 };
    if (!ground_init(&grid, OFFSET_EXTENT)) {
        CHECK(false, "ground_init");
        return failures;
    }
    puts("  (the two \"cannot register\" lines are the rejections under test)");
    CHECK(!ground_layer_register(&grid, (GroundLayer){ "no hook", &recorder, NULL }),
          "a layer without catch_up is refused");
    const GroundLayer layer = { "recorder", &recorder, recorder_catch_up };
    bool all_fit = true;
    for (int32_t i = 0; i < GROUND_MAX_LAYERS; i++) {
        all_fit = all_fit && ground_layer_register(&grid, layer);
    }
    CHECK(all_fit, "24 layers register");
    CHECK(!ground_layer_register(&grid, layer), "the 25th layer is refused");
    ground_shutdown(&grid);
    return failures;
}

static int32_t test_active_tile_gets_no_catch_up(void) {
    int32_t failures = 0;
    GroundGrid grid;
    Recorder recorder = { .watched = WATCHED_TILE };
    if (!ground_init(&grid, WIDE_EXTENT) ||
        !ground_layer_register(&grid, (GroundLayer){ "recorder", &recorder, recorder_catch_up })) {
        CHECK(false, "fixture");
        return failures;
    }
    step_at(&grid, FOCUS_SOUTH_WEST, ASLEEP_STEPS, EXACT_DT_S);
    CHECK(recorder.calls == 0, "tiles that stay in the active rect are never caught up");
    CHECK(grid.calendar_s == (double)(ASLEEP_STEPS * EXACT_DT_S), "the calendar adds up the steps");
    ground_shutdown(&grid);
    return failures;
}

static int32_t test_sleeping_tile_is_caught_up_once(void) {
    int32_t failures = 0;
    GroundGrid grid;
    Recorder recorder = { .watched = WATCHED_TILE };
    Recorder second = recorder;
    if (!ground_init(&grid, WIDE_EXTENT) ||
        !ground_layer_register(&grid, (GroundLayer){ "recorder", &recorder, recorder_catch_up }) ||
        !ground_layer_register(&grid, (GroundLayer){ "second", &second, recorder_catch_up })) {
        CHECK(false, "fixture");
        return failures;
    }
    step_at(&grid, FOCUS_SOUTH_WEST, 1, EXACT_DT_S);
    step_at(&grid, FOCUS_NORTH_EAST, ASLEEP_STEPS, EXACT_DT_S);
    CHECK(recorder.watched_calls == 0, "a tile is not caught up while it sleeps");
    step_at(&grid, FOCUS_SOUTH_WEST, 3, EXACT_DT_S);
    CHECK(recorder.watched_calls == 1, "a woken tile is caught up exactly once");
    CHECK(recorder.watched_elapsed_s == ASLEEP_STEPS * EXACT_DT_S,
          "600 missed steps of dt are 600 * dt of elapsed time");
    CHECK(second.watched_calls == 1 && second.watched_elapsed_s == recorder.watched_elapsed_s,
          "and so is every other layer");
    ground_shutdown(&grid);
    return failures;
}

static int32_t test_catch_up_sums_changing_steps(void) {
    int32_t failures = 0;
    GroundGrid grid;
    Recorder recorder = { .watched = WATCHED_TILE };
    if (!ground_init(&grid, WIDE_EXTENT) ||
        !ground_layer_register(&grid, (GroundLayer){ "recorder", &recorder, recorder_catch_up })) {
        CHECK(false, "fixture");
        return failures;
    }
    step_at(&grid, FOCUS_SOUTH_WEST, 1, EXACT_DT_S);
    step_at(&grid, FOCUS_NORTH_EAST, 10, EXACT_DT_S);
    step_at(&grid, FOCUS_NORTH_EAST, 1, 3600.0f); /* the calendar skips an hour */
    step_at(&grid, FOCUS_NORTH_EAST, 4, 0.0f);    /* and then stands still */
    step_at(&grid, FOCUS_SOUTH_WEST, 1, EXACT_DT_S);
    CHECK(recorder.watched_elapsed_s == 10 * EXACT_DT_S + 3600.0f,
          "elapsed is calendar time, however it was spread over the missed steps");
    ground_shutdown(&grid);
    return failures;
}

static int32_t test_unvisited_tile_is_owed_the_time_since_start(void) {
    int32_t failures = 0;
    GroundGrid grid;
    Recorder recorder = { .watched = WATCHED_TILE };
    if (!ground_init(&grid, WIDE_EXTENT) ||
        !ground_layer_register(&grid, (GroundLayer){ "recorder", &recorder, recorder_catch_up })) {
        CHECK(false, "fixture");
        return failures;
    }
    step_at(&grid, FOCUS_NORTH_EAST, 40, EXACT_DT_S);
    step_at(&grid, FOCUS_SOUTH_WEST, 1, EXACT_DT_S);
    CHECK(recorder.watched_calls == 1 && recorder.watched_elapsed_s == 40 * EXACT_DT_S,
          "a tile first reached at step 41 is caught up by the 40 steps before it");
    CHECK(recorder.calls == GROUND_ACTIVE_TILES_X * GROUND_ACTIVE_TILES_Y,
          "every tile of the new active rect woke");
    ground_shutdown(&grid);
    return failures;
}

static int32_t test_write_brings_a_sleeping_tile_up_to_date(void) {
    int32_t failures = 0;
    GroundGrid grid;
    Recorder recorder = { .watched = WATCHED_TILE };
    if (!ground_init(&grid, WIDE_EXTENT) ||
        !ground_layer_register(&grid, (GroundLayer){ "recorder", &recorder, recorder_catch_up })) {
        CHECK(false, "fixture");
        return failures;
    }
    const GroundRect box = { -230, -90, -222, -78 }; /* over the watched tile's north-east corner */
    step_at(&grid, FOCUS_SOUTH_WEST, 1, EXACT_DT_S);
    step_at(&grid, FOCUS_NORTH_EAST, 100, EXACT_DT_S);
    recorder.calls = 0; /* the tiles of the north-east rect woke too */
    CHECK(same_rect(ground_prepare_write(&grid, box), box), "the rect to write is on the grid");
    CHECK(recorder.calls == 4, "the four tiles under the box are caught up, no other");
    CHECK(recorder.watched_elapsed_s == 100 * EXACT_DT_S, "by all the time they slept so far");
    ground_prepare_write(&grid, box);
    CHECK(recorder.calls == 4, "a second write in the same step finds them up to date");
    step_at(&grid, FOCUS_NORTH_EAST, 7, EXACT_DT_S);
    step_at(&grid, FOCUS_SOUTH_WEST, 1, EXACT_DT_S);
    CHECK(recorder.watched_calls == 2 && recorder.watched_elapsed_s == 7 * EXACT_DT_S,
          "on waking, the written tile ages only by the time since the write");
    ground_shutdown(&grid);
    return failures;
}

static int32_t test_write_to_awake_or_missing_ground_catches_nothing_up(void) {
    int32_t failures = 0;
    GroundGrid grid;
    Recorder recorder = { .watched = WATCHED_TILE };
    if (!ground_init(&grid, WIDE_EXTENT) ||
        !ground_layer_register(&grid, (GroundLayer){ "recorder", &recorder, recorder_catch_up })) {
        CHECK(false, "fixture");
        return failures;
    }
    step_at(&grid, FOCUS_SOUTH_WEST, 5, EXACT_DT_S);
    ground_prepare_write(&grid, WATCHED_TILE);
    CHECK(recorder.calls == 0, "an awake tile is up to date");
    const GroundRect beyond = ground_prepare_write(&grid, (GroundRect){ 256, 0, 300, 40 });
    CHECK(recorder.calls == 0 && beyond.iy0 == beyond.iy1, "off the grid there is no cell");
    ground_shutdown(&grid);
    return failures;
}

/* The rule behind the wake-ups: steps while awake + catch-ups = the calendar, for each tile and
 * each layer, on any path. The walk crosses the grid and its edges; writes land on the way. */
static int32_t test_every_tile_is_given_all_the_time(void) {
    int32_t failures = 0;
    GroundGrid grid;
    TileTimes first = { 0 }, second = { 0 };
    if (!ground_init(&grid, WIDE_EXTENT) ||
        !ground_layer_register(&grid, (GroundLayer){ "first", &first, tile_times_catch_up }) ||
        !ground_layer_register(&grid, (GroundLayer){ "second", &second, tile_times_catch_up })) {
        CHECK(false, "fixture");
        return failures;
    }
    for (int32_t step = 0; step < WALK_STEPS; step++) {
        const float turn = (float)step * 0.05f;
        const float dt_s = (float)(step % 3) * EXACT_DT_S; /* EXACT_DT_S on average */
        ground_step(&grid, (Vec2){ 70.0f * sinf(turn), 16.0f + 60.0f * cosf(turn * 0.7f) }, dt_s);
        tile_times_step(&first, &grid, dt_s);
        tile_times_step(&second, &grid, dt_s);
        const int32_t ix = step * 37 % 512 - 256;
        ground_prepare_write(&grid, (GroundRect){ ix, -ix / 2, ix + 5, 9 - ix / 2 });
    }
    ground_prepare_write(&grid, ground_bounds(&grid));
    const double calendar_s = WALK_STEPS * (double)EXACT_DT_S;
    int32_t wrong = first.strays + second.strays;
    for (int32_t tile = 0; tile < WIDE_TILES; tile++) {
        wrong += first.given_s[tile] != calendar_s || second.given_s[tile] != calendar_s;
    }
    CHECK(wrong == 0, "awake steps and catch-ups of every tile add up to the calendar");
    ground_shutdown(&grid);
    return failures;
}

static int32_t test_focus_off_the_grid_wakes_nothing(void) {
    int32_t failures = 0;
    GroundGrid grid;
    Recorder recorder = { 0 };
    if (!ground_init(&grid, WIDE_EXTENT) ||
        !ground_layer_register(&grid, (GroundLayer){ "recorder", &recorder, recorder_catch_up })) {
        CHECK(false, "fixture");
        return failures;
    }
    step_at(&grid, (Vec2){ -500.0f, 900.0f }, 5, EXACT_DT_S);
    CHECK(recorder.calls == 0, "an active rect that misses the grid has no tiles to wake");
    step_at(&grid, (Vec2){ -64.0f, -32.0f }, 1, EXACT_DT_S);
    CHECK(recorder.calls == GROUND_ACTIVE_TILES_X * GROUND_ACTIVE_TILES_Y / 4,
          "at the world corner only the stored quarter of the rect wakes");
    ground_shutdown(&grid);
    return failures;
}

static int32_t test_hash_is_repeatable_and_sees_the_path(void) {
    int32_t failures = 0;
    uint32_t first = hash_after_walk(FOCUS_NORTH_EAST), again = hash_after_walk(FOCUS_NORTH_EAST);
    uint32_t other_path = hash_after_walk((Vec2){ 32.0f, -8.0f });
    CHECK(first == again, "the same walk gives the same ground hash");
    CHECK(first != other_path, "a different walk gives a different ground hash");
    GroundGrid grid;
    if (!ground_init(&grid, WIDE_EXTENT)) {
        CHECK(false, "ground_init");
        return failures;
    }
    const uint32_t untouched = ground_hash(&grid);
    grid.active.ix1++;
    CHECK(ground_hash(&grid) != untouched, "the hash covers the active rect");
    grid.active.ix1--;
    grid.tile_current_at_s[WIDE_TILES - 1] = 1.0;
    CHECK(ground_hash(&grid) != untouched, "and every tile clock, down to the last");
    ground_shutdown(&grid);
    return failures;
}

static bool same_rect(GroundRect a, GroundRect b) {
    return a.ix0 == b.ix0 && a.iy0 == b.iy0 && a.ix1 == b.ix1 && a.iy1 == b.iy1;
}

static void fill_plane(const GroundGrid *grid, float *field) {
    const GroundRect bounds = ground_bounds(grid);
    for (int32_t iy = bounds.iy0; iy < bounds.iy1; iy++) {
        for (int32_t ix = bounds.ix0; ix < bounds.ix1; ix++) {
            field[ground_index(grid, ix, iy)] =
                plane_at(ground_cell_centre((GroundCell){ ix, iy }));
        }
    }
}

static float plane_at(Vec2 pos) {
    return 2.0f * pos.x - 3.0f * pos.y + 5.0f;
}

static void recorder_catch_up(void *state, GroundRect tile_rect, float elapsed_calendar_s) {
    Recorder *recorder = state;
    recorder->calls++;
    if (same_rect(tile_rect, recorder->watched)) {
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

static void step_at(GroundGrid *grid, Vec2 focus, int32_t steps, float dt_s) {
    for (int32_t i = 0; i < steps; i++) {
        ground_step(grid, focus, dt_s);
    }
}

static uint32_t hash_after_walk(Vec2 turn_at) {
    GroundGrid grid;
    if (!ground_init(&grid, WIDE_EXTENT)) {
        return 0;
    }
    step_at(&grid, FOCUS_SOUTH_WEST, 30, EXACT_DT_S);
    step_at(&grid, turn_at, 30, EXACT_DT_S);
    step_at(&grid, FOCUS_SOUTH_WEST, 30, EXACT_DT_S);
    uint32_t hash = ground_hash(&grid);
    ground_shutdown(&grid);
    return hash;
}
