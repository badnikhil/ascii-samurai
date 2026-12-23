/* The ground grid on the 128 m world: 512 x 512 cells, 256 x 192 of them stepped. The micro lines
 * (sum, relax, sample, cell_of) are the yardstick a ground system's own line is held against; they
 * and the debug layer are not part of a frame. */
#include "bench.h"

#include <math.h>

#include "ground.h"
#include "ground_debug.h"
#include "terrain.h"

#define TERRAIN_POSTS 128
#define RELAX_RATE 0.01f
#define SCREEN_COLS 320 /* one sample per cell of the world grid at the default size */
#define SCREEN_ROWS 90
#define SCREEN_CPM 8.0f
#define SCREEN_RPM 4.0f
#define SCREEN_RISE_RPM 2.8f
#define SIDE_HORIZON_ROW 64
#define TRAIL_M 30.0f /* a stain trail this long crosses the screen */
#define TRAIL_STEP_M 0.1f
#define GROUND_STEP_BUDGET_US 5.0 /* the grid's own share of a step */
#define DRAW_TOPDOWN_BUDGET_US 20.0
#define DRAW_SIDE_BUDGET_US 10.0

enum { FIELD_COLS = 512 };

static const Vec2 FOCUS = { 64.0f, 64.0f }; /* on the hill, the active rect inside the grid */

typedef struct {
    Terrain terrain;
    SimClock clock;
    GroundGrid grid;
    float *field;
    GroundDebug debug;
    Grid screen;
} Stage;

static bool stage_init(Stage *stage);
static void stage_free(Stage *stage);
static void lay_trail(Stage *stage);
static void time_sum(Bench *bench, GroundRect rect);
static void time_relax(Bench *bench, GroundRect rect);
static float sum_rect(const GroundGrid *grid, const float *field, GroundRect rect);
static void relax_rect(const GroundGrid *grid, float *field, GroundRect rect);
static float sample_screen(const Stage *stage);
static Vec2 screen_pos(int32_t col, int32_t row);

BENCH(ground_step_awake, "ground_step (192 tiles awake)", BENCH_PART, GROUND_STEP_BUDGET_US) {
    Stage stage;
    if (stage_init(&stage)) {
        while (bench_next_frame(bench)) {
            clock_step(&stage.clock);
            bench_begin(bench);
            ground_step(&stage.grid, FOCUS, &stage.clock);
            bench_end(bench);
        }
    }
    stage_free(&stage);
}

/* the focus crosses a tile's middle line every step, the worst a runner can do */
BENCH(ground_step_waking, "ground_step (12 tiles wake)", BENCH_PART, GROUND_STEP_BUDGET_US) {
    Stage stage;
    if (stage_init(&stage)) {
        while (bench_next_frame(bench)) {
            const Vec2 focus = { FOCUS.x + (float)(bench->frame % 2) * GROUND_TILE_M, FOCUS.y };
            clock_step(&stage.clock);
            bench_begin(bench);
            ground_step(&stage.grid, focus, &stage.clock);
            bench_end(bench);
        }
    }
    stage_free(&stage);
}

BENCH(ground_debug_step, "ground debug stain + fade (49k cells)", BENCH_PART, BENCH_NO_BUDGET) {
    Stage stage;
    if (stage_init(&stage)) {
        while (bench_next_frame(bench)) {
            bench_begin(bench);
            ground_debug_stain(&stage.debug, FOCUS);
            ground_debug_step(&stage.debug, clock_calendar_dt_s(&stage.clock));
            bench_end(bench);
        }
    }
    stage_free(&stage);
}

BENCH(ground_debug_draw_topdown, "ground debug draw, topdown (30 m trail)", BENCH_OFF_FRAME,
      DRAW_TOPDOWN_BUDGET_US) {
    const GroundTopdownFrame frame = { SCREEN_CPM, SCREEN_RPM, SCREEN_RISE_RPM,
                                       FOCUS.x * SCREEN_CPM - SCREEN_COLS / 2,
                                       -FOCUS.y * SCREEN_RPM - SCREEN_ROWS / 2 };
    Stage stage;
    if (stage_init(&stage)) {
        lay_trail(&stage);
        while (bench_next_frame(bench)) {
            bench_begin(bench);
            ground_debug_draw_topdown(&stage.debug, &stage.terrain, frame, &stage.screen);
            bench_end(bench);
        }
    }
    stage_free(&stage);
}

BENCH(ground_debug_draw_side, "ground debug draw, side", BENCH_OFF_FRAME, DRAW_SIDE_BUDGET_US) {
    const GroundSideFrame frame = { SCREEN_CPM, SCREEN_RPM, FOCUS.x * SCREEN_CPM - SCREEN_COLS / 2,
                                    FOCUS.y, SIDE_HORIZON_ROW };
    Stage stage;
    if (stage_init(&stage)) {
        lay_trail(&stage);
        while (bench_next_frame(bench)) {
            bench_begin(bench);
            ground_debug_draw_side(&stage.debug, &stage.terrain, frame, &stage.screen);
            bench_end(bench);
        }
    }
    stage_free(&stage);
}

BENCH(ground_sum_active, "ground sum, active rect (49k cells)", BENCH_OFF_FRAME, BENCH_NO_BUDGET) {
    time_sum(bench, ground_active_rect(FOCUS));
}

BENCH(ground_sum_field, "ground sum, whole field (262k cells)", BENCH_OFF_FRAME, BENCH_NO_BUDGET) {
    time_sum(bench, (GroundRect){ 0, 0, FIELD_COLS, FIELD_COLS });
}

BENCH(ground_relax_active, "ground relax, active rect (49k cells)", BENCH_OFF_FRAME,
      BENCH_NO_BUDGET) {
    time_relax(bench, ground_active_rect(FOCUS));
}

BENCH(ground_relax_field, "ground relax, whole field (262k cells)", BENCH_OFF_FRAME,
      BENCH_NO_BUDGET) {
    time_relax(bench, (GroundRect){ 0, 0, FIELD_COLS, FIELD_COLS });
}

BENCH(ground_sample, "ground sample bilinear (320x90)", BENCH_OFF_FRAME, BENCH_NO_BUDGET) {
    Stage stage;
    if (stage_init(&stage)) {
        while (bench_next_frame(bench)) {
            bench_begin(bench);
            const float sum = sample_screen(&stage);
            bench_keep(&sum);
            bench_end(bench);
        }
    }
    stage_free(&stage);
}

BENCH(ground_cell_of, "ground_cell_of (320x90)", BENCH_OFF_FRAME, BENCH_NO_BUDGET) {
    while (bench_next_frame(bench)) {
        int32_t sum = 0;
        bench_begin(bench);
        for (int32_t row = 0; row < SCREEN_ROWS; row++) {
            for (int32_t col = 0; col < SCREEN_COLS; col++) {
                const GroundCell cell = ground_cell_of(screen_pos(col, row));
                sum += cell.ix + cell.iy;
            }
        }
        bench_keep(&sum);
        bench_end(bench);
    }
}

BENCH(ground_cell_of_floorf, "ground_cell_of, with floorf", BENCH_OFF_FRAME, BENCH_NO_BUDGET) {
    while (bench_next_frame(bench)) {
        int32_t sum = 0;
        bench_begin(bench);
        for (int32_t row = 0; row < SCREEN_ROWS; row++) {
            for (int32_t col = 0; col < SCREEN_COLS; col++) {
                const Vec2 pos = screen_pos(col, row);
                sum += (int32_t)floorf(pos.x * GROUND_CELLS_PER_M);
                sum += (int32_t)floorf(pos.y * GROUND_CELLS_PER_M);
            }
        }
        bench_keep(&sum);
        bench_end(bench);
    }
}

/* in place: the debug layer keeps pointers into the stage */
static bool stage_init(Stage *stage) {
    *stage = (Stage){ 0 };
    if (!terrain_init(&stage->terrain, TERRAIN_POSTS, TERRAIN_POSTS)) {
        return false;
    }
    terrain_add_hill(&stage->terrain, FOCUS, 2.5f, 9.0f);
    clock_init(&stage->clock);
    if (!ground_init(&stage->grid, (GroundRect){ 0, 0, FIELD_COLS, FIELD_COLS }, &stage->clock) ||
        !ground_debug_init(&stage->debug, &stage->grid) ||
        !grid_init(&stage->screen, SCREEN_COLS, SCREEN_ROWS)) {
        return false;
    }
    stage->field = ground_field_alloc(&stage->grid, sizeof *stage->field);
    if (!stage->field) {
        return false;
    }
    for (int32_t i = 0; i < FIELD_COLS * FIELD_COLS; i++) {
        stage->field[i] = (float)(i % 97) * 0.01f;
    }
    ground_step(&stage->grid, FOCUS, &stage->clock);
    return true;
}

static void stage_free(Stage *stage) {
    ground_field_free(stage->field);
    grid_free(&stage->screen);
    ground_debug_shutdown(&stage->debug);
    ground_shutdown(&stage->grid);
    terrain_shutdown(&stage->terrain);
}

/* what a walk leaves behind: a fading line of stains through the middle of the screen */
static void lay_trail(Stage *stage) {
    for (float along_m = -TRAIL_M / 2; along_m < TRAIL_M / 2; along_m += TRAIL_STEP_M) {
        ground_debug_stain(&stage->debug, (Vec2){ FOCUS.x + along_m, FOCUS.y + along_m * 0.3f });
        ground_debug_step(&stage->debug, clock_calendar_dt_s(&stage->clock));
    }
}

static void time_sum(Bench *bench, GroundRect rect) {
    Stage stage;
    if (stage_init(&stage)) {
        while (bench_next_frame(bench)) {
            bench_begin(bench);
            const float sum = sum_rect(&stage.grid, stage.field, rect);
            bench_keep(&sum);
            bench_end(bench);
        }
    }
    stage_free(&stage);
}

static void time_relax(Bench *bench, GroundRect rect) {
    Stage stage;
    if (stage_init(&stage)) {
        while (bench_next_frame(bench)) {
            bench_begin(bench);
            relax_rect(&stage.grid, stage.field, rect);
            bench_keep(stage.field);
            bench_end(bench);
        }
    }
    stage_free(&stage);
}

static float sum_rect(const GroundGrid *grid, const float *field, GroundRect rect) {
    const GroundRect stored = ground_clip(grid, rect);
    float sum = 0;
    for (int32_t iy = stored.iy0; iy < stored.iy1; iy++) {
        const float *cell = field + ground_index(grid, stored.ix0, iy);
        for (int32_t col = 0; col < stored.ix1 - stored.ix0; col++) {
            sum += cell[col];
        }
    }
    return sum;
}

/* the plain read-modify-write loop that a ground system is made of */
static void relax_rect(const GroundGrid *grid, float *field, GroundRect rect) {
    const GroundRect stored = ground_clip(grid, rect);
    for (int32_t iy = stored.iy0; iy < stored.iy1; iy++) {
        float *cell = field + ground_index(grid, stored.ix0, iy);
        for (int32_t col = 0; col < stored.ix1 - stored.ix0; col++) {
            cell[col] += (1.0f - cell[col]) * RELAX_RATE;
        }
    }
}

/* one bilinear sample per screen cell, as a renderer reads a ground field */
static float sample_screen(const Stage *stage) {
    float sum = 0;
    for (int32_t row = 0; row < SCREEN_ROWS; row++) {
        for (int32_t col = 0; col < SCREEN_COLS; col++) {
            sum += ground_sample_f32(stage->field, ground_taps(&stage->grid, screen_pos(col, row)));
        }
    }
    return sum;
}

static Vec2 screen_pos(int32_t col, int32_t row) {
    return (Vec2){ FOCUS.x + ((float)(col - SCREEN_COLS / 2) + 0.5f) / SCREEN_CPM,
                   FOCUS.y + ((float)(row - SCREEN_ROWS / 2) + 0.5f) / SCREEN_RPM };
}
