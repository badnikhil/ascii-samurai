/* The engine-core lines: the scripted scene on the island at the default settings (1920x1080,
 * 6x12 cells, 8 cells per metre), one sim step and one draw per view. */
#include "bench.h"

#include "scene.h"
#include "settings.h"

#define DRAW_ALPHA 0.5f
#define SCENE_STEP_BUDGET_US \
    55.0 /* clock and bodies 5, wind 45, ground grid and its test layer 5 */

static void time_view_draw(Bench *bench, ViewKind view);
static void advance_script(Scene *scene);

BENCH(scene_step, "scene_step (1 entity + ground grid + camera)", BENCH_SIM, SCENE_STEP_BUDGET_US) {
    Settings settings;
    Scene scene;
    Input input = { 0 };
    settings_defaults(&settings);
    SceneConfig config = {
        scene_find("island"), { .seed = settings.seed }, settings.view, settings.cells_per_metre
    };
    if (!scene_init(&scene, &config)) {
        return; /* timed nothing: the run fails */
    }
    while (bench_next_frame(bench)) {
        scene_script(&scene, &input);
        bench_begin(bench);
        scene_step(&scene, &input);
        bench_end(bench);
    }
    scene_shutdown(&scene);
}

BENCH(view_topdown_draw, "view topdown draw (320x90 + fine)", BENCH_DRAW_TOPDOWN, BENCH_NO_BUDGET) {
    time_view_draw(bench, VIEW_TOPDOWN);
}

BENCH(view_side_draw, "view side draw (320x90 + fine)", BENCH_DRAW_SIDE, BENCH_NO_BUDGET) {
    time_view_draw(bench, VIEW_SIDE);
}

static void time_view_draw(Bench *bench, ViewKind view) {
    Settings settings;
    Scene scene;
    ViewOut out;
    settings_defaults(&settings);
    SceneConfig config = {
        scene_find("island"), { .seed = settings.seed }, view, settings.cells_per_metre
    };
    if (!scene_init(&scene, &config)) {
        return; /* timed nothing: the run fails */
    }
    if (view_out_init(&out, settings.fb_w / settings.cell_w, settings.fb_h / settings.cell_h)) {
        while (bench_next_frame(bench)) {
            advance_script(&scene);
            bench_begin(bench);
            scene_draw(&scene, DRAW_ALPHA, &out);
            bench_end(bench);
        }
        view_out_free(&out);
    }
    scene_shutdown(&scene);
}

static void advance_script(Scene *scene) {
    Input input = { 0 };
    scene_script(scene, &input);
    scene_step(scene, &input);
}
