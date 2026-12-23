/* Grass on the 128 m world: the whole active rect sown with a meadow, the wide view at 1920x1080.
 */
#include "bench.h"

#include "grass_draw.h"
#include "grass_sow.h"
#include "sim.h"
#include "view.h"

#define SEED 7
#define SCREEN_COLS 320 /* 1920x1080 in 6x12 cells */
#define SCREEN_ROWS 90
#define DEFAULT_CPM 16.0f
#define STEP_BUDGET_US 150.0
#define TOPDOWN_BUDGET_US 1200.0
#define ANY_ZOOM_BUDGET_US 1500.0
#define SIDE_BUDGET_US 400.0

static const Vec2 FOCUS = { 64.0f, 64.0f }; /* the hill top; the active rect is inside the ground */
static const Vec2 PLUCKED = { 0.5f, 0.2f };

typedef struct {
    Sim sim; /* for its terrain, clock, grid and grass */
    ViewOut out;
} Meadow;

static bool meadow_init(Meadow *meadow);
static void meadow_free(Meadow *meadow);
static void time_draw(Bench *bench, ViewKind view, float cells_per_metre);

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

/* what the grass adds to a picture: its shade and its blades */
BENCH(grass_topdown, "grass from above (16 per m)", BENCH_PART, TOPDOWN_BUDGET_US) {
    time_draw(bench, VIEW_TOPDOWN, DEFAULT_CPM);
}

BENCH(grass_topdown_wide, "grass from above (8 per m)", BENCH_OFF_FRAME, ANY_ZOOM_BUDGET_US) {
    time_draw(bench, VIEW_TOPDOWN, DEFAULT_CPM / 2);
}

BENCH(grass_topdown_widest, "grass from above (4 per m)", BENCH_OFF_FRAME, ANY_ZOOM_BUDGET_US) {
    time_draw(bench, VIEW_TOPDOWN, DEFAULT_CPM / 4);
}

BENCH(grass_side, "grass from the side (16 per m)", BENCH_PART, SIDE_BUDGET_US) {
    time_draw(bench, VIEW_SIDE, DEFAULT_CPM);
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
    terrain_add_hill(&meadow->sim.terrain, FOCUS, 2.5f, 9.0f);
    grass_sow(&meadow->sim.grass, &meadow->sim.terrain);
    ground_step(&meadow->sim.ground, FOCUS, &meadow->sim.clock);
    grass_step(&meadow->sim.grass, SIM_DT_S);
    return true;
}

static void meadow_free(Meadow *meadow) {
    view_out_free(&meadow->out);
    sim_shutdown(&meadow->sim);
}

/* Before every frame the picture is drawn anew without grass: the blades must meet the ground, not
 * the blades of the frame before, which would hide every one of them. */
static void time_draw(Bench *bench, ViewKind view, float cells_per_metre) {
    Meadow meadow;
    if (meadow_init(&meadow)) {
        Grass *grass = &meadow.sim.grass;
        const Terrain *terrain = &meadow.sim.terrain;
        const Vec3 look_at = { FOCUS.x, FOCUS.y, terrain_height(terrain, FOCUS.x, FOCUS.y) };
        const Camera camera = { look_at, look_at, cells_per_metre };
        const ViewScene scene = { &meadow.sim, &camera, 1.0f, look_at, 0 };
        const ViewFrame frame = view_frame_make(view, &scene, &meadow.out.world);
        while (bench_next_frame(bench)) {
            grass->is_sown = false;
            view_draw(view, &scene, &meadow.out);
            grass->is_sown = true;
            bench_begin(bench);
            if (view == VIEW_TOPDOWN) {
                grass_shade_ground(grass, &frame, &meadow.out.world);
                grass_draw_topdown(grass, terrain, &frame, &meadow.out);
            } else {
                grass_draw_side(grass, terrain, &frame, &meadow.out);
            }
            bench_end(bench);
        }
    }
    meadow_free(&meadow);
}
