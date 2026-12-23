/* Grass on the 128 m world: the whole active rect sown with a meadow, the wide view at 1920x1080.
 */
#include "bench.h"

#include "grass_draw.h"
#include "sim.h"
#include "view.h"

#define SEED 7
#define SCREEN_COLS 320 /* 1920x1080 in 6x12 cells */
#define SCREEN_ROWS 90
#define DEFAULT_CPM 16.0f
#define STEP_BUDGET_US 110.0
#define DRAW_TOPDOWN_BUDGET_US 420.0 /* the final drawings' budgets, GRASS-05 and GRASS-06 */
#define DRAW_SIDE_BUDGET_US 300.0
#define SHADE_BUDGET_US 100.0

static const Vec2 FOCUS = { 64.0f, 64.0f }; /* the active rect is inside the ground */
static const Vec2 PLUCKED = { 0.5f, 0.2f };

typedef struct {
    Sim sim; /* for its terrain, clock, grid and grass */
    ViewOut out;
} Meadow;

static bool meadow_init(Meadow *meadow);
static void meadow_free(Meadow *meadow);
static Camera camera_over_the_meadow(void);
static void time_draw(Bench *bench, ViewKind view);

/* plucked again before it comes to rest, though a tuft at rest costs the same */
BENCH(grass_step, "grass_step (49k tufts swaying)", BENCH_PART, STEP_BUDGET_US) {
    Meadow meadow;
    if (meadow_init(&meadow)) {
        while (bench_next_frame(bench)) {
            if (bench->frame % 60 == 0) {
                grass_pluck(&meadow.sim.grass, PLUCKED);
            }
            bench_begin(bench);
            grass_step(&meadow.sim.grass, SIM_DT_S);
            bench_end(bench);
        }
    }
    meadow_free(&meadow);
}

/* the worst step: the active rect has moved by a tile, which happens every 4 m of a walk */
BENCH(grass_step_moving, "grass_step (active rect moves)", BENCH_OFF_FRAME, BENCH_NO_BUDGET) {
    Meadow meadow;
    if (meadow_init(&meadow)) {
        while (bench_next_frame(bench)) {
            const Vec2 focus = { FOCUS.x + (float)(bench->frame % 2) * GROUND_TILE_M, FOCUS.y };
            ground_step(&meadow.sim.ground, focus, &meadow.sim.clock);
            bench_begin(bench);
            grass_step(&meadow.sim.grass, SIM_DT_S);
            bench_end(bench);
        }
    }
    meadow_free(&meadow);
}

BENCH(grass_draw_topdown, "grass_draw_topdown (16 per m)", BENCH_PART, DRAW_TOPDOWN_BUDGET_US) {
    time_draw(bench, VIEW_TOPDOWN);
}

BENCH(grass_draw_side, "grass_draw_side (16 per m)", BENCH_PART, DRAW_SIDE_BUDGET_US) {
    time_draw(bench, VIEW_SIDE);
}

BENCH(grass_shade_ground, "grass_shade_ground (320x90)", BENCH_PART, SHADE_BUDGET_US) {
    Meadow meadow;
    if (meadow_init(&meadow)) {
        const Camera camera = camera_over_the_meadow();
        const ViewScene scene = { &meadow.sim, &camera, 1.0f, camera.look_at, 0 };
        const ViewFrame frame = view_frame_make(VIEW_TOPDOWN, &scene, &meadow.out.world);
        view_draw(VIEW_TOPDOWN, &scene, &meadow.out);
        while (bench_next_frame(bench)) {
            bench_begin(bench);
            grass_shade_ground(&meadow.sim.grass, &frame, &meadow.out.world);
            bench_end(bench);
        }
    }
    meadow_free(&meadow);
}

BENCH(grass_sow, "grass_sow (128 x 128 m)", BENCH_OFF_FRAME, BENCH_NO_BUDGET) {
    Meadow meadow;
    if (meadow_init(&meadow)) {
        while (bench_next_frame(bench)) {
            bench_begin(bench);
            grass_sow(&meadow.sim.grass, &meadow.sim.terrain);
            bench_end(bench);
        }
    }
    meadow_free(&meadow);
}

BENCH(grass_hash, "grass_hash (active rect)", BENCH_OFF_FRAME, BENCH_NO_BUDGET) {
    Meadow meadow;
    if (meadow_init(&meadow)) {
        while (bench_next_frame(bench)) {
            bench_begin(bench);
            const uint32_t hash = grass_hash(&meadow.sim.grass);
            bench_keep(&hash);
            bench_end(bench);
        }
    }
    meadow_free(&meadow);
}

static bool meadow_init(Meadow *meadow) {
    *meadow = (Meadow){ 0 };
    if (!sim_init(&meadow->sim, &(SimConfig){ .seed = SEED }) ||
        !view_out_init(&meadow->out, SCREEN_COLS, SCREEN_ROWS)) {
        return false;
    }
    grass_sow(&meadow->sim.grass, &meadow->sim.terrain);
    ground_step(&meadow->sim.ground, FOCUS, &meadow->sim.clock);
    grass_step(&meadow->sim.grass, SIM_DT_S);
    return true;
}

static void meadow_free(Meadow *meadow) {
    view_out_free(&meadow->out);
    sim_shutdown(&meadow->sim);
}

static Camera camera_over_the_meadow(void) {
    const Vec3 look_at = { FOCUS.x, FOCUS.y, 0 };
    return (Camera){ look_at, look_at, DEFAULT_CPM };
}

static void time_draw(Bench *bench, ViewKind view) {
    Meadow meadow;
    if (meadow_init(&meadow)) {
        const Camera camera = camera_over_the_meadow();
        const ViewScene scene = { &meadow.sim, &camera, 1.0f, camera.look_at, 0 };
        const ViewFrame frame = view_frame_make(view, &scene, &meadow.out.world);
        void (*draw)(const Grass *, const Terrain *, const ViewFrame *, ViewOut *) =
            view == VIEW_TOPDOWN ? grass_draw_topdown : grass_draw_side;
        while (bench_next_frame(bench)) {
            /* on the depths of a whole picture, or the blades would meet an empty screen */
            view_draw(view, &scene, &meadow.out);
            bench_begin(bench);
            draw(&meadow.sim.grass, &meadow.sim.terrain, &frame, &meadow.out);
            bench_end(bench);
        }
    }
    meadow_free(&meadow);
}
