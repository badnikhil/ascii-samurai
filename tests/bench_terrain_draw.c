/* The bare ground on the island at 1920x1080 and 16 cells per metre, along a run of 4.5 m/s: on the
 * bare rock of the ridge, which costs most, and at the shore with half of the picture in the sea.
 */
#include "bench.h"

#include "scene.h"
#include "terrain_draw.h"

#define SEED 7
#define SCREEN_COLS 320
#define SCREEN_ROWS 90
#define CPM 16.0f
#define RUN_M_PER_FRAME (4.5f / 60)
#define TURN_FRAMES 120 /* there and back again */
#define TOPDOWN_BUDGET_US 350.0
#define SIDE_BUDGET_US 320.0 /* a hillside over the whole picture; 150 at the shore */
#define ZOOM_BUDGET_US 2000.0

static const Vec2 RIDGE = { 508, 580 }, SHORE = { 512, 203 };

static void time_ground(Bench *bench, ViewKind view, Vec2 place, float zoom_per_frame);

BENCH(ground_topdown_rock, "ground from above (rock, running)", BENCH_PART, TOPDOWN_BUDGET_US) {
    time_ground(bench, VIEW_TOPDOWN, RIDGE, 0);
}

BENCH(ground_topdown_sea, "ground from above (shore, running)", BENCH_PART, TOPDOWN_BUDGET_US) {
    time_ground(bench, VIEW_TOPDOWN, SHORE, 0);
}

/* every cell is worked out anew in every frame, for the 0.3 s of a zoom */
BENCH(ground_topdown_zoom, "ground from above (rock, zooming)", BENCH_OFF_FRAME, ZOOM_BUDGET_US) {
    time_ground(bench, VIEW_TOPDOWN, RIDGE, 0.013f);
}

BENCH(ground_side_rock, "ground from the side (rock, running)", BENCH_PART, SIDE_BUDGET_US) {
    time_ground(bench, VIEW_SIDE, RIDGE, 0);
}

BENCH(ground_side_sea, "ground from the side (shore, running)", BENCH_PART, SIDE_BUDGET_US) {
    time_ground(bench, VIEW_SIDE, SHORE, 0);
}

static void time_ground(Bench *bench, ViewKind view, Vec2 place, float zoom_per_frame) {
    ViewOut out = { 0 };
    static Sim sim; /* view_frame_make reads its terrain */
    if (!sim_init(&sim, &(SimConfig){ .seed = SEED, .ground = SIM_GROUND_ISLAND })) {
        return; /* timed nothing: the run fails */
    }
    const Terrain *terrain = &sim.terrain;
    if (view_out_init(&out, SCREEN_COLS, SCREEN_ROWS)) {
        while (bench_next_frame(bench)) {
            const int32_t frame = bench->frame % TURN_FRAMES;
            const int32_t way = frame < TURN_FRAMES / 2 ? frame : TURN_FRAMES - frame;
            const float x = place.x + 0.8f * RUN_M_PER_FRAME * (float)way;
            const float y = place.y + 0.6f * RUN_M_PER_FRAME * (float)way;
            const Vec3 at = { x, y, terrain_height(terrain, x, y) };
            const Camera camera = { at, at, CPM * (1 + zoom_per_frame * (float)way) };
            const ViewScene scene = { .sim = &sim, .camera = &camera, .alpha = 1, .focus = at };
            const Camera after_zoom = { at, at, CPM };
            const ViewFrame view_frame = view_frame_gliding(view, &scene, &after_zoom, &out.world);
            sim.clock.step++;
            grid_clear(&out.world);
            bench_begin(bench);
            if (view == VIEW_TOPDOWN) {
                terrain_draw_topdown(sim_land(&sim), &sim.clock, &view_frame, &out);
            } else {
                terrain_draw_side(sim_land(&sim), &sim.clock, &view_frame, &out);
            }
            bench_end(bench);
        }
    }
    view_out_free(&out);
    sim_shutdown(&sim);
}
