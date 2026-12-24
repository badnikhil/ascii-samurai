/* The rain in a downpour: one step of its drops, in calm weather and as she runs, and the drops in
 * the view from above; the water on the ground, and what the 3D picture is told of it. */
#include "bench.h"

#include <stdlib.h>

#include "look_scene.h"
#include "rain_draw.h"
#include "scene.h"

#define DOWNPOUR_MM_H 20.0f
#define FILL_STEPS 120
#define RUN_M 0.1f /* in a step: 6 m/s */
#define COLS 160
#define ROWS 90

static Scene *new_downpour(void);
static void time_steps(Bench *bench, float along_m);

BENCH(rain_step, "rain_step a downpour", BENCH_PART, 150.0) {
    time_steps(bench, 0);
}

BENCH(rain_step_running, "rain_step a downpour (she runs)", BENCH_PART, 150.0) {
    time_steps(bench, RUN_M);
}

BENCH(rain_draw, "rain_draw_topdown a downpour", BENCH_PART, 400.0) {
    Scene *scene = new_downpour();
    ViewOut out = { 0 };
    if (scene && view_out_init(&out, COLS, ROWS)) {
        const Vec3 at = { 64, 64, 0 };
        const Camera camera = { at, at, 16 };
        const ViewScene seen = { &scene->sim, .camera = &camera, .alpha = 1, .focus = at };
        const ViewFrame frame = view_frame_make(VIEW_TOPDOWN, &seen, &out.world);
        while (bench_next_frame(bench)) {
            grid_clear(&out.fine);
            bench_begin(bench);
            rain_draw_topdown(&scene->sim.rain, &frame, &out);
            bench_end(bench);
        }
        view_out_free(&out);
    }
    if (scene) {
        scene_shutdown(scene);
    }
    free(scene);
}

BENCH(puddles_step, "puddles_step in a downpour", BENCH_PART, 100.0) {
    Scene *scene = new_downpour();
    if (!scene) {
        return;
    }
    Sim *sim = &scene->sim;
    const PuddlesAround around = { &sim->atmosphere, &sim->sky,  &sim->terrain, &sim->colliders,
                                   &sim->grass,      &sim->rain, &sim->clock,   &sim->biomes };
    while (bench_next_frame(bench)) {
        clock_step(&sim->clock);
        bench_begin(bench);
        puddles_step(&sim->puddles, &around);
        bench_end(bench);
    }
    scene_shutdown(scene);
    free(scene);
}

BENCH(look_collect_wet, "look_scene_collect on wet ground", BENCH_PART, 1500.0) {
    static LookScene look;
    Scene *scene = new_downpour();
    if (!scene) {
        return;
    }
    if (look_scene_init(&look)) {
        const LookFrom from = { &scene->sim, &scene->orbit, &scene->eye,      NIGHT_READABLE,
                                1,           16.0f / 9,     scene->def->dress };
        while (bench_next_frame(bench)) {
            bench_begin(bench);
            look_scene_collect(&look, &from);
            bench_end(bench);
        }
        look_scene_shutdown(&look);
    }
    scene_shutdown(scene);
    free(scene);
}

static Scene *new_downpour(void) {
    Scene *scene = calloc(1, sizeof *scene);
    const SceneConfig config = { .def = scene_find("lane"),
                                 .sim = { .seed = 7 },
                                 .cells_per_metre = 16 };
    if (!scene || !scene_init(scene, &config)) {
        free(scene);
        return NULL;
    }
    scene_hold_rain(scene, DOWNPOUR_MM_H);
    const Input still = input_neutral();
    for (int32_t i = 0; i < FILL_STEPS; i++) {
        scene_step(scene, &still);
    }
    return scene;
}

static void time_steps(Bench *bench, float along_m) {
    Scene *scene = new_downpour();
    if (!scene) {
        return;
    }
    Sim *sim = &scene->sim;
    RainAround around = { &sim->atmosphere, &sim->wind, &sim->terrain,
                          &sim->colliders,  { 40, 64 }, sim->clock.step };
    while (bench_next_frame(bench)) {
        around.step++;
        around.centre_m.x += around.centre_m.x < 90 ? along_m : -50;
        bench_begin(bench);
        rain_step(&sim->rain, &around, SIM_DT_S);
        bench_end(bench);
    }
    scene_shutdown(scene);
    free(scene);
}
