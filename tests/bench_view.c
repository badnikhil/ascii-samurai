/* The fixed cost of the draw contract, already inside the whole-draw lines of bench_scene.c:
 * clearing the planes of both grids and hiding cells between them. */
#include "bench.h"

#include "scene.h"
#include "settings.h"

#define DRAW_ALPHA 0.5f
#define CLEAR_RESOLVE_BUDGET_US 200 /* world, figures and hero; 150 without her grid */

typedef void (*InkFn)(Grid *fine);

static void time_clear_and_resolve(Bench *bench, InkFn ink);
static void leave_as_drawn(Grid *fine);
static void ink_every_cell(Grid *fine);

BENCH(view_clear_resolve, "view clear + resolve (scene)", BENCH_PART, CLEAR_RESOLVE_BUDGET_US) {
    time_clear_and_resolve(bench, leave_as_drawn);
}

BENCH(view_clear_resolve_full, "view clear + resolve (fine grid full)", BENCH_PART,
      CLEAR_RESOLVE_BUDGET_US) {
    time_clear_and_resolve(bench, ink_every_cell);
}

static void time_clear_and_resolve(Bench *bench, InkFn ink) {
    Settings settings;
    Scene scene;
    ViewOut out;
    settings_defaults(&settings);
    SceneConfig config = {
        NULL, { .seed = settings.seed }, VIEW_TOPDOWN, settings.cells_per_metre
    };
    if (!scene_init(&scene, &config)) {
        return; /* timed nothing: the run fails */
    }
    if (view_out_init(&out, settings.fb_w / settings.cell_w, settings.fb_h / settings.cell_h)) {
        while (bench_next_frame(bench)) {
            scene_draw(&scene, DRAW_ALPHA, &out);
            ink(&out.fine);
            bench_begin(bench);
            view_resolve_occlusion(&out);
            grid_clear(&out.world);
            grid_clear(&out.fine);
            grid_clear(&out.sky);
            bench_end(bench);
        }
        view_out_free(&out);
    }
    scene_shutdown(&scene);
}

static void leave_as_drawn(Grid *fine) {
    (void)fine;
}

/* the worst case: every world cell has figure cells in front of it */
static void ink_every_cell(Grid *fine) {
    for (int32_t i = 0; i < fine->cols * fine->rows; i++) {
        fine->cells[i] = cell_of('#', (Rgb){ 200, 200, 200 });
        fine->depth_m[i] = -DEPTH_FAR_M;
    }
}
