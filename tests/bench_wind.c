/* The wind: one step of the whole field, and what it costs to read it by the point and by the row
 * (256 x 192 ground cells, the active rectangle of everything that grows). */
#include "bench.h"

#include "clock.h"
#include "view_grounds.h"
#include "wind_draw.h"

#define SEED 7u
#define GROUND_CELL_M 0.25f
#define GROUND_COLS 256
#define GROUND_ROWS 192
#define POINTS 10000
#define STEP_BUDGET_US 45.0
#define POINT_STRIDE_M 0.37f
#define SCREEN_COLS 320
#define SCREEN_ROWS 90
#define SCREEN_CPM 16.0f

static const Vec2 CENTRE_M = { 48.0f, 64.0f };
static const Vec2 HELD = { 0, 0 }; /* the mean is held, what the weather asks for has no say */
static const Vec2 GROUND_CORNER_M = { 16.0f, 40.0f };
static const Vec2 GALE_MPS = { 14.0f, 9.0f };

static WindField *new_gale(void);
static void time_arrows(Bench *bench, ViewKind kind);

/* a gale: the pattern scrolls most often and there are fronts to draw */
BENCH(wind_step, "wind_step 80x80 (gale)", BENCH_PART, STEP_BUDGET_US) {
    WindField *wind = new_gale();
    while (wind && bench_next_frame(bench)) {
        bench_begin(bench);
        wind_step(wind, CENTRE_M, HELD, SIM_DT_S);
        bench_end(bench);
    }
    free(wind);
}

/* the whole pattern at once: at the start, and after a jump of more than 144 m */
BENCH(wind_init, "wind_init (whole pattern)", BENCH_OFF_FRAME, BENCH_NO_BUDGET) {
    WindField *wind = new_gale();
    while (wind && bench_next_frame(bench)) {
        bench_begin(bench);
        wind_init(wind, SEED, CENTRE_M, HELD);
        bench_end(bench);
    }
    free(wind);
}

BENCH(wind_at_ref, "wind_at_ref x10000 points", BENCH_OFF_FRAME, BENCH_NO_BUDGET) {
    WindField *wind = new_gale();
    while (wind && bench_next_frame(bench)) {
        Vec2 sum = { 0, 0 };
        bench_begin(bench);
        for (int32_t i = 0; i < POINTS; i++) {
            float x_m = GROUND_CORNER_M.x + (float)(i % 100) * POINT_STRIDE_M;
            float y_m = GROUND_CORNER_M.y + (float)(i / 100) * POINT_STRIDE_M;
            sum = vec2_add(sum, wind_at_ref(wind, x_m, y_m));
        }
        bench_keep(&sum);
        bench_end(bench);
    }
    free(wind);
}

BENCH(wind_row, "wind_row 256x192 ground cells", BENCH_OFF_FRAME, BENCH_NO_BUDGET) {
    WindField *wind = new_gale();
    float u[GROUND_COLS], v[GROUND_COLS];
    while (wind && bench_next_frame(bench)) {
        float factor = wind_height_factor(0.3f, WIND_ROUGHNESS_SHORT_GRASS_M);
        bench_begin(bench);
        for (int32_t row = 0; row < GROUND_ROWS; row++) {
            float y_m = GROUND_CORNER_M.y + ((float)row + 0.5f) * GROUND_CELL_M;
            float x0_m = GROUND_CORNER_M.x + 0.5f * GROUND_CELL_M;
            wind_row(wind, (WindRow){ x0_m, y_m, GROUND_CELL_M, GROUND_COLS, factor }, u, v);
            bench_keep(u);
            bench_keep(v);
        }
        bench_end(bench);
    }
    free(wind);
}

/* the debug layer: off unless asked for, so it is in no frame total */
BENCH(wind_draw_topdown, "wind_draw_topdown (arrows)", BENCH_OFF_FRAME, BENCH_NO_BUDGET) {
    time_arrows(bench, VIEW_TOPDOWN);
}

BENCH(wind_draw_side, "wind_draw_side (arrows)", BENCH_OFF_FRAME, BENCH_NO_BUDGET) {
    time_arrows(bench, VIEW_SIDE);
}

static void time_arrows(Bench *bench, ViewKind kind) {
    const Vec3 look_at = { CENTRE_M.x, CENTRE_M.y, 0 };
    const Sim *sim = level_ground();
    Camera camera = { look_at, look_at, SCREEN_CPM };
    ViewScene scene = { sim, &camera, 1.0f, look_at, 0 };
    ViewOut out;
    WindField *wind = new_gale();
    if (view_out_init(&out, SCREEN_COLS, SCREEN_ROWS)) {
        ViewFrame frame = view_frame_make(kind, &scene, &out.world);
        while (wind && bench_next_frame(bench)) {
            grid_clear(&out.world);
            bench_begin(bench);
            if (kind == VIEW_TOPDOWN) {
                wind_draw_topdown(wind, &sim->terrain, &frame, &out);
            } else {
                wind_draw_side(wind, &sim->terrain, &frame, &out);
            }
            bench_end(bench);
        }
        view_out_free(&out);
    }
    free(wind);
}

/* NULL when there is no memory: the line times nothing and the run fails */
static WindField *new_gale(void) {
    WindField *wind = malloc(sizeof *wind);
    if (wind) {
        wind_init(wind, SEED, CENTRE_M, HELD);
        wind_set_mean(wind, GALE_MPS);
    }
    return wind;
}
