/* The island: making it at start-up, and what its relief costs to draw. The whole-draw lines of
 * bench_scene.c show it at the start; these stand on the ridge, and open the map. */
#include "bench.h"

#include "scene.h"
#include "settings.h"

#define GENERATE_BUDGET_US 1500000.0
#define GENERATE_RUNS 3 /* most of a second each: too long to do in every measured frame */
#define DRAW_BUDGET_US 1000.0
#define MAP_DRAW_BUDGET_US 2000.0 /* nothing else of the picture is drawn in detail then */

static void time_draw_on_the_ridge(Bench *bench, ViewKind view, float cells_per_metre);
static void time_draw(Bench *bench, Scene *scene);
static bool open_scene(Scene *scene, ViewKind view, float cells_per_metre);
static Vec3 highest_point(const Terrain *t);

BENCH(terrain_generate, "terrain_generate 1024^2", BENCH_OFF_FRAME, GENERATE_BUDGET_US) {
    Stopwatch watch = stopwatch_start();
    for (int32_t i = 0; i < GENERATE_RUNS; i++) {
        Terrain terrain;
        if (!terrain_generate(&terrain, 7)) {
            return; /* timed nothing: the run fails */
        }
        terrain_shutdown(&terrain);
    }
    double run_us = stopwatch_elapsed_us(watch) / GENERATE_RUNS;
    while (bench_next_frame(bench)) {
        bench_sample_us(bench, run_us);
    }
    bench_note(bench, "mean of 3 runs in both columns");
}

BENCH(topdown_ridge, "view topdown draw, island ridge", BENCH_PART, DRAW_BUDGET_US) {
    time_draw_on_the_ridge(bench, VIEW_TOPDOWN, 16);
}

BENCH(topdown_ridge_close, "view topdown draw, island ridge, close", BENCH_PART, DRAW_BUDGET_US) {
    time_draw_on_the_ridge(bench, VIEW_TOPDOWN, 32);
}

BENCH(side_ridge, "view side draw, island ridge", BENCH_PART, DRAW_BUDGET_US) {
    time_draw_on_the_ridge(bench, VIEW_SIDE, 16);
}

BENCH(island_map, "view topdown draw, island map", BENCH_PART, MAP_DRAW_BUDGET_US) {
    Scene scene;
    if (open_scene(&scene, VIEW_TOPDOWN, 16)) {
        scene.map = true;
        time_draw(bench, &scene);
        scene_shutdown(&scene);
    }
}

static void time_draw_on_the_ridge(Bench *bench, ViewKind view, float cells_per_metre) {
    Scene scene;
    if (open_scene(&scene, view, cells_per_metre)) {
        Vec3 top = highest_point(&scene.sim.terrain);
        Entity *marker = &scene.sim.world.ents[scene.marker];
        marker->pos = marker->prev = top;
        camera_come_to_rest(&scene.camera, scene.view, top.z);
        time_draw(bench, &scene);
        scene_shutdown(&scene);
    }
}

static void time_draw(Bench *bench, Scene *scene) {
    Settings settings;
    ViewOut out;
    settings_defaults(&settings);
    if (view_out_init(&out, settings.fb_w / settings.cell_w, settings.fb_h / settings.cell_h)) {
        while (bench_next_frame(bench)) {
            bench_begin(bench);
            scene_draw(scene, 1, &out);
            bench_end(bench);
        }
        view_out_free(&out);
    }
}

static bool open_scene(Scene *scene, ViewKind view, float cells_per_metre) {
    const SceneConfig config = { scene_find("island"), { .seed = 7 }, view, cells_per_metre };
    return scene_init(scene, &config);
}

static Vec3 highest_point(const Terrain *t) {
    int32_t highest = 0;
    for (int32_t i = 0; i < t->posts_x * t->posts_y; i++) {
        highest = t->height[i] > t->height[highest] ? i : highest;
    }
    return (Vec3){ (float)(highest % t->posts_x), (float)(highest / t->posts_x),
                   t->height[highest] };
}
