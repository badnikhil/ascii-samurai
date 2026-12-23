/* The ground grid on the 128 m world: 512 x 512 cells, 256 x 192 of them stepped. The micro lines
 * (sum, relax, sample, cell_of) are the yardstick a ground system's own line is held against; they
 * and the debug layer are not part of a frame. */
#include "bench.h"

#include "ground.h"
#include "ground_debug.h"
#include "sim.h"
#include "view.h"

#define SEED 1
#define RELAX_RATE 0.01f
#define SCREEN_COLS 320 /* one sample per cell of the world grid at the default size */
#define SCREEN_ROWS 90
#define SCREEN_CPM 8.0f
#define SCREEN_RPM 4.0f
#define TRAIL_M 30.0f /* a stain trail this long crosses the screen */
#define TRAIL_STEP_M 0.1f
#define GROUND_STEP_BUDGET_US 5.0 /* the grid's own share of a step */
#define DRAW_TOPDOWN_BUDGET_US 20.0
#define DRAW_SIDE_BUDGET_US 10.0

enum { FIELD_COLS = 512 };

static const Vec2 FOCUS = { 64.0f, 64.0f }; /* on the hill, the active rect inside the grid */

typedef struct {
    Sim sim; /* for its terrain, clock and grid */
    float *field;
    GroundDebug debug;
    ViewOut out;
} Stage;

static bool stage_init(Stage *stage);
static void stage_free(Stage *stage);
static ViewFrame lay_trail_and_look(Stage *stage, ViewKind view);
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
            clock_step(&stage.sim.clock);
            bench_begin(bench);
            ground_step(&stage.sim.ground, FOCUS, &stage.sim.clock);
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
            clock_step(&stage.sim.clock);
            bench_begin(bench);
            ground_step(&stage.sim.ground, focus, &stage.sim.clock);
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
            ground_debug_step(&stage.debug, clock_calendar_dt_s(&stage.sim.clock));
            bench_end(bench);
        }
    }
    stage_free(&stage);
}

BENCH(ground_debug_draw_topdown, "ground debug draw, topdown (30 m trail)", BENCH_OFF_FRAME,
      DRAW_TOPDOWN_BUDGET_US) {
    Stage stage;
    if (stage_init(&stage)) {
        const ViewFrame frame = lay_trail_and_look(&stage, VIEW_TOPDOWN);
        while (bench_next_frame(bench)) {
            bench_begin(bench);
            ground_debug_draw_topdown(&stage.debug, &stage.sim.terrain, &frame, &stage.out.world);
            bench_end(bench);
        }
    }
    stage_free(&stage);
}

BENCH(ground_debug_draw_side, "ground debug draw, side", BENCH_OFF_FRAME, DRAW_SIDE_BUDGET_US) {
    Stage stage;
    if (stage_init(&stage)) {
        const ViewFrame frame = lay_trail_and_look(&stage, VIEW_SIDE);
        while (bench_next_frame(bench)) {
            bench_begin(bench);
            ground_debug_draw_side(&stage.debug, &stage.sim.terrain, &frame, &stage.out.world);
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

/* in place: the debug layer keeps pointers into the stage */
static bool stage_init(Stage *stage) {
    *stage = (Stage){ 0 };
    if (!sim_init(&stage->sim, &(SimConfig){ .seed = SEED })) {
        return false;
    }
    terrain_add_hill(&stage->sim.terrain, FOCUS, 2.5f, 9.0f);
    if (!ground_debug_init(&stage->debug, &stage->sim.ground) ||
        !view_out_init(&stage->out, SCREEN_COLS, SCREEN_ROWS)) {
        return false;
    }
    stage->field = ground_field_alloc(&stage->sim.ground, sizeof *stage->field);
    if (!stage->field) {
        return false;
    }
    for (int32_t i = 0; i < FIELD_COLS * FIELD_COLS; i++) {
        stage->field[i] = (float)(i % 97) * 0.01f;
    }
    ground_step(&stage->sim.ground, FOCUS, &stage->sim.clock);
    return true;
}

static void stage_free(Stage *stage) {
    ground_field_free(stage->field);
    view_out_free(&stage->out);
    ground_debug_shutdown(&stage->debug);
    sim_shutdown(&stage->sim);
}

/* what a walk leaves behind, a fading line of stains, through the middle of the screen */
static ViewFrame lay_trail_and_look(Stage *stage, ViewKind view) {
    for (float along_m = -TRAIL_M / 2; along_m < TRAIL_M / 2; along_m += TRAIL_STEP_M) {
        ground_debug_stain(&stage->debug, (Vec2){ FOCUS.x + along_m, FOCUS.y + along_m * 0.3f });
        ground_debug_step(&stage->debug, clock_calendar_dt_s(&stage->sim.clock));
    }
    const Vec3 look_at = { FOCUS.x, FOCUS.y, 2.5f };
    const Camera camera = { look_at, look_at, SCREEN_CPM };
    const ViewScene scene = { &stage->sim, &camera, 1.0f, look_at, &stage->debug, 0 };
    grid_clear(&stage->out.world);
    return view_frame_make(view, &scene, &stage->out.world);
}

static void time_sum(Bench *bench, GroundRect rect) {
    Stage stage;
    if (stage_init(&stage)) {
        while (bench_next_frame(bench)) {
            bench_begin(bench);
            const float sum = sum_rect(&stage.sim.ground, stage.field, rect);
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
            relax_rect(&stage.sim.ground, stage.field, rect);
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
            sum += ground_sample_f32(stage->field,
                                     ground_taps(&stage->sim.ground, screen_pos(col, row)));
        }
    }
    return sum;
}

static Vec2 screen_pos(int32_t col, int32_t row) {
    return (Vec2){ FOCUS.x + ((float)(col - SCREEN_COLS / 2) + 0.5f) / SCREEN_CPM,
                   FOCUS.y + ((float)(row - SCREEN_ROWS / 2) + 0.5f) / SCREEN_RPM };
}
