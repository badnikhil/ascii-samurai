#include "selftest.h"

#include <math.h>
#include <stdio.h>

#include "ground.h"
#include "ground_debug.h"
#include "platform.h"
#include "world.h"

#define BENCH_WARMUP_RUNS 10
#define BENCH_RUNS 120
#define US_PER_S 1e6
#define NS_PER_US 1e3
#define RELAX_RATE 0.01f
#define STEP_DT_S (1.0f / 60.0f)
#define SCREEN_COLS 320 /* the default view: one sample per world-grid cell */
#define SCREEN_ROWS 90
#define SCREEN_COLS_PER_M 8.0f
#define SCREEN_ROWS_PER_M 4.0f
#define SCREEN_RISE_ROWS_PER_M 2.8f /* the top-down view's 0.7 of a row per row of height */
#define SIDE_HORIZON_ROW 64
#define TRAIL_M 30.0f /* a stain trail this long crosses the benched screen */
#define TRAIL_STEP_M 0.1f

enum {
    ACTIVE_CELLS = GROUND_ACTIVE_COLS * GROUND_ACTIVE_ROWS,
    FIELD_COLS = 512, /* the 128 m engine world */
    FIELD_CELLS = FIELD_COLS * FIELD_COLS,
    ACTIVE_TILES = GROUND_ACTIVE_TILES_X * GROUND_ACTIVE_TILES_Y,
    SCREEN_SAMPLES = SCREEN_COLS * SCREEN_ROWS
};

typedef struct {
    GroundGrid grid;
    float *field;
    GroundDebug debug;
    World world; /* for its terrain: the focus is on the hill, so the lattice is lifted */
    Grid screen;
    Vec2 focus;      /* the active rect around it lies inside the grid */
    float checksum;  /* keeps every pass's result alive */
    int32_t wake_at; /* alternates so that one line of tiles wakes per ground_step */
} Fixture;

typedef struct {
    const char *name;
    int32_t items;
    const char *item; /* what an item is, for the "ns per ..." column */
    void (*run)(Fixture *fixture);
} Pass;

static bool fixture_init(Fixture *fixture);
static void fixture_free(Fixture *fixture);
static void lay_trail(Fixture *fixture);
static void time_pass(const Pass *pass, Fixture *fixture);
static void pass_sum_active(Fixture *fixture);
static void pass_sum_active_lanes(Fixture *fixture);
static void pass_sum_field(Fixture *fixture);
static void pass_relax_active(Fixture *fixture);
static void pass_relax_active_plain(Fixture *fixture);
static void pass_relax_field(Fixture *fixture);
static void pass_sample_screen(Fixture *fixture);
static void pass_cell_of_screen(Fixture *fixture);
static void pass_floorf_screen(Fixture *fixture);
static void pass_step_steady(Fixture *fixture);
static void pass_step_waking(Fixture *fixture);
static void pass_debug_step(Fixture *fixture);
static void pass_debug_draw_topdown(Fixture *fixture);
static void pass_debug_draw_side(Fixture *fixture);
static float sum_rect(const GroundGrid *grid, const float *field, GroundRect rect);
static void relax_rect(const GroundGrid *grid, float *field, GroundRect rect);
static Vec2 screen_pos(const Fixture *fixture, int32_t col, int32_t row);
static void ignore_catch_up(void *state, GroundRect tile_rect, float elapsed_calendar_s);

static const Pass PASSES[] = {
    { "ground sum, active rect 49k", ACTIVE_CELLS, "cell", pass_sum_active },
    { "ground sum, 49k, 16 lanes", ACTIVE_CELLS, "cell", pass_sum_active_lanes },
    { "ground sum, whole field 262k", FIELD_CELLS, "cell", pass_sum_field },
    { "ground relax, active rect 49k", ACTIVE_CELLS, "cell", pass_relax_active },
    { "ground relax, 49k, plain row loop", ACTIVE_CELLS, "cell", pass_relax_active_plain },
    { "ground relax, whole field 262k", FIELD_CELLS, "cell", pass_relax_field },
    { "ground sample bilinear, 320x90", SCREEN_SAMPLES, "sample", pass_sample_screen },
    { "ground_cell_of, 320x90", SCREEN_SAMPLES, "call", pass_cell_of_screen },
    { "the same with floorf", SCREEN_SAMPLES, "call", pass_floorf_screen },
    { "ground_step, 192 tiles awake", ACTIVE_TILES, "tile", pass_step_steady },
    { "ground_step, 12 tiles wake", ACTIVE_TILES, "tile", pass_step_waking },
    { "ground debug stain + fade, 49k", ACTIVE_CELLS, "cell", pass_debug_step },
    { "ground debug draw, topdown", SCREEN_SAMPLES, "screen cell", pass_debug_draw_topdown },
    { "ground debug draw, side", SCREEN_COLS, "column", pass_debug_draw_side },
};

void bench_ground_run(void) {
    Fixture fixture;
    if (!fixture_init(&fixture)) {
        puts("  ground: skipped (fixture)");
        return;
    }
    for (size_t i = 0; i < sizeof PASSES / sizeof PASSES[0]; i++) {
        time_pass(&PASSES[i], &fixture);
    }
    fixture_free(&fixture);
}

/* in place: the layers keep pointers into the fixture */
static bool fixture_init(Fixture *fixture) {
    *fixture = (Fixture){ .focus = { 64.0f, 64.0f } };
    world_init(&fixture->world, 1);
    const GroundLayer layer = { "bench", fixture, ignore_catch_up };
    bool ok = ground_init(&fixture->grid, (GroundRect){ 0, 0, FIELD_COLS, FIELD_COLS }) &&
              ground_layer_register(&fixture->grid, layer) &&
              ground_debug_init(&fixture->debug, &fixture->grid) &&
              grid_init(&fixture->screen, SCREEN_COLS, SCREEN_ROWS);
    fixture->field = ok ? ground_field_alloc(&fixture->grid, sizeof *fixture->field) : NULL;
    if (!fixture->field) {
        fixture_free(fixture);
        return false;
    }
    for (int32_t i = 0; i < FIELD_CELLS; i++) {
        fixture->field[i] = (float)(i % 97) * 0.01f;
    }
    ground_step(&fixture->grid, fixture->focus, STEP_DT_S);
    lay_trail(fixture);
    return true;
}

static void fixture_free(Fixture *fixture) {
    ground_field_free(fixture->field);
    grid_free(&fixture->screen);
    ground_debug_shutdown(&fixture->debug);
    ground_shutdown(&fixture->grid);
}

/* what a walk leaves behind: a fading line of stains through the middle of the screen */
static void lay_trail(Fixture *fixture) {
    for (float along_m = -TRAIL_M / 2; along_m < TRAIL_M / 2; along_m += TRAIL_STEP_M) {
        Vec2 at = { fixture->focus.x + along_m, fixture->focus.y + along_m * 0.3f };
        ground_debug_stain(&fixture->debug, at);
        ground_debug_step(&fixture->debug, STEP_DT_S);
    }
}

static void time_pass(const Pass *pass, Fixture *fixture) {
    double mean_us = 0, worst_us = 0;
    for (int32_t run = -BENCH_WARMUP_RUNS; run < BENCH_RUNS; run++) {
        double t0 = platform_seconds();
        pass->run(fixture);
        double us = (platform_seconds() - t0) * US_PER_S;
        if (run >= 0) {
            mean_us += us / BENCH_RUNS;
            worst_us = fmax(worst_us, us);
        }
    }
    printf("  cpu  %-34s mean %7.2f  worst %7.2f us  %7.3f ns per %s\n", pass->name, mean_us,
           worst_us, mean_us * NS_PER_US / pass->items, pass->item);
}

static void pass_sum_active(Fixture *fixture) {
    fixture->checksum += sum_rect(&fixture->grid, fixture->field, fixture->grid.active);
}

/* one running sum per column of a tile: the sixteen adds of a chunk do not wait for each other */
static void pass_sum_active_lanes(Fixture *fixture) {
    GroundSpans spans = ground_spans(&fixture->grid, fixture->grid.active);
    float lane[GROUND_TILE_CELLS] = { 0 };
    for (int32_t s = 0; s < spans.count; s++) {
        for (int32_t row = 0; row < spans.span[s].rows; row++) {
            const float *cell = fixture->field + ground_span_row(spans.span[s], row);
            for (int32_t first = 0; first < spans.span[s].cols; first += GROUND_TILE_CELLS) {
                for (int32_t i = 0; i < GROUND_TILE_CELLS; i++) {
                    lane[i] += cell[first + i];
                }
            }
        }
    }
    for (int32_t i = 0; i < GROUND_TILE_CELLS; i++) {
        fixture->checksum += lane[i];
    }
}

static void pass_sum_field(Fixture *fixture) {
    fixture->checksum += sum_rect(&fixture->grid, fixture->field, ground_bounds(&fixture->grid));
}

static void pass_relax_active(Fixture *fixture) {
    relax_rect(&fixture->grid, fixture->field, fixture->grid.active);
}

/* the row loop a system would write first: its trip count is not known to the compiler */
static void pass_relax_active_plain(Fixture *fixture) {
    GroundSpans spans = ground_spans(&fixture->grid, fixture->grid.active);
    for (int32_t s = 0; s < spans.count; s++) {
        for (int32_t row = 0; row < spans.span[s].rows; row++) {
            float *cell = fixture->field + ground_span_row(spans.span[s], row);
            for (int32_t col = 0; col < spans.span[s].cols; col++) {
                cell[col] += (1.0f - cell[col]) * RELAX_RATE;
            }
        }
    }
}

static void pass_relax_field(Fixture *fixture) {
    relax_rect(&fixture->grid, fixture->field, ground_bounds(&fixture->grid));
}

static void pass_sample_screen(Fixture *fixture) {
    float sum = 0;
    for (int32_t row = 0; row < SCREEN_ROWS; row++) {
        for (int32_t col = 0; col < SCREEN_COLS; col++) {
            GroundTaps taps = ground_taps(&fixture->grid, screen_pos(fixture, col, row));
            sum += ground_sample_f32(fixture->field, taps);
        }
    }
    fixture->checksum += sum;
}

static void pass_cell_of_screen(Fixture *fixture) {
    int32_t sum = 0;
    for (int32_t row = 0; row < SCREEN_ROWS; row++) {
        for (int32_t col = 0; col < SCREEN_COLS; col++) {
            GroundCell cell = ground_cell_of(screen_pos(fixture, col, row));
            sum += cell.ix + cell.iy;
        }
    }
    fixture->checksum += (float)sum;
}

static void pass_floorf_screen(Fixture *fixture) {
    int32_t sum = 0;
    for (int32_t row = 0; row < SCREEN_ROWS; row++) {
        for (int32_t col = 0; col < SCREEN_COLS; col++) {
            Vec2 pos = screen_pos(fixture, col, row);
            sum += (int32_t)floorf(pos.x * GROUND_CELLS_PER_M);
            sum += (int32_t)floorf(pos.y * GROUND_CELLS_PER_M);
        }
    }
    fixture->checksum += (float)sum;
}

static void pass_step_steady(Fixture *fixture) {
    ground_step(&fixture->grid, fixture->focus, STEP_DT_S);
}

static void pass_step_waking(Fixture *fixture) {
    fixture->wake_at ^= 1;
    Vec2 focus = { fixture->focus.x + (float)fixture->wake_at * GROUND_TILE_M, fixture->focus.y };
    ground_step(&fixture->grid, focus, STEP_DT_S);
}

static void pass_debug_step(Fixture *fixture) {
    ground_debug_stain(&fixture->debug, fixture->focus);
    ground_debug_step(&fixture->debug, 0.0f); /* dt 0: the full pass, and the trail stays */
}

static void pass_debug_draw_topdown(Fixture *fixture) {
    const GroundTopdownFrame frame = { SCREEN_COLS_PER_M, SCREEN_ROWS_PER_M, SCREEN_RISE_ROWS_PER_M,
                                       fixture->focus.x * SCREEN_COLS_PER_M - SCREEN_COLS / 2,
                                       -fixture->focus.y * SCREEN_ROWS_PER_M - SCREEN_ROWS / 2 };
    ground_debug_draw_topdown(&fixture->debug, &fixture->world.terrain, frame, &fixture->screen);
}

static void pass_debug_draw_side(Fixture *fixture) {
    const GroundSideFrame frame = { SCREEN_COLS_PER_M, SCREEN_ROWS_PER_M,
                                    fixture->focus.x * SCREEN_COLS_PER_M - SCREEN_COLS / 2,
                                    fixture->focus.y, SIDE_HORIZON_ROW };
    ground_debug_draw_side(&fixture->debug, &fixture->world.terrain, frame, &fixture->screen);
}

static float sum_rect(const GroundGrid *grid, const float *field, GroundRect rect) {
    GroundSpans spans = ground_spans(grid, rect);
    float sum = 0;
    for (int32_t s = 0; s < spans.count; s++) {
        for (int32_t row = 0; row < spans.span[s].rows; row++) {
            const float *cell = field + ground_span_row(spans.span[s], row);
            for (int32_t col = 0; col < spans.span[s].cols; col++) {
                sum += cell[col];
            }
        }
    }
    return sum;
}

/* rect is tile aligned, so each row is walked in whole tiles (the PERF note in ground.h) */
static void relax_rect(const GroundGrid *grid, float *field, GroundRect rect) {
    GroundSpans spans = ground_spans(grid, rect);
    for (int32_t s = 0; s < spans.count; s++) {
        for (int32_t row = 0; row < spans.span[s].rows; row++) {
            float *cell = field + ground_span_row(spans.span[s], row);
            for (int32_t first = 0; first < spans.span[s].cols; first += GROUND_TILE_CELLS) {
                for (int32_t i = first; i < first + GROUND_TILE_CELLS; i++) {
                    cell[i] += (1.0f - cell[i]) * RELAX_RATE;
                }
            }
        }
    }
}

static Vec2 screen_pos(const Fixture *fixture, int32_t col, int32_t row) {
    return (Vec2){ fixture->focus.x + ((float)(col - SCREEN_COLS / 2) + 0.5f) / SCREEN_COLS_PER_M,
                   fixture->focus.y + ((float)(row - SCREEN_ROWS / 2) + 0.5f) / SCREEN_ROWS_PER_M };
}

static void ignore_catch_up(void *state, GroundRect tile_rect, float elapsed_calendar_s) {
    Fixture *fixture = state;
    fixture->checksum += (float)tile_rect.ix0 * elapsed_calendar_s;
}
