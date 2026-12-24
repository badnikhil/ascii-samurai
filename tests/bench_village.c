/* The village: how long it takes to lay it out, to make its faces, and what a whole picture takes
 * the card where most of it is seen. The GL line needs a display. */
#include "bench.h"

#include "glr.h"
#include "hidden_gl.h"
#include "look_scene.h"
#include "scene.h"

#define FB_W 1920
#define FB_H 1080
#define CELL_W 12
#define CELL_H 24
#define US_PER_MS 1e3
#define SOLSTICE_DAY 172
#define ZOOMED_OUT_M 40
#define MAKE_BUDGET_US 300000 /* once, at the start */
#define FACES_BUDGET_US 30000 /* once, at the first picture */
#define GPU_BUDGET_US 1500    /* of the village alone; 1000 are meant at the usual distance */
#define MAKE_RUNS 3

typedef struct {
    Scene scene;
    LookScene look;
    Atlas atlas;
    Grid hud;
    GlrFrame frame;
    bool gl_open;
} Walk;

static bool walk_open(Walk *walk);
static bool walk_open_gl(Walk *walk, Bench *bench);
static void walk_close(Walk *walk);
static void collect(Walk *walk);

BENCH(village_make, "village_make", BENCH_OFF_FRAME, MAKE_BUDGET_US) {
    static Walk walk;
    static Village village;
    if (walk_open(&walk)) {
        Stopwatch watch = stopwatch_start();
        for (int32_t i = 0; i < MAKE_RUNS; i++) {
            village_make(&village, sim_land(&walk.scene.sim), 7);
        }
        const double run_us = stopwatch_elapsed_us(watch) / MAKE_RUNS;
        while (bench_next_frame(bench)) {
            bench_sample_us(bench, run_us);
        }
        bench_note(bench, "mean of 3 runs in both columns");
    }
    walk_close(&walk);
}

BENCH(village_faces, "village_look_collect, the first time", BENCH_OFF_FRAME, FACES_BUDGET_US) {
    static Walk walk;
    if (walk_open(&walk)) {
        while (bench_next_frame(bench)) {
            VillageLook look = { 0 };
            bench_begin(bench);
            village_look_collect(&look, &walk.scene.sim.village, &walk.scene.sim.terrain);
            bench_end(bench);
            village_look_free(&look);
        }
    }
    walk_close(&walk);
}

/* the same picture with and without it, in turn */
BENCH(village_gpu, "village gpu (from the square, 40 m)", BENCH_PART, GPU_BUDGET_US) {
    static Walk walk;
    if (walk_open(&walk) && walk_open_gl(&walk, bench)) {
        collect(&walk);
        VillageLook *village = &walk.look.village;
        const int32_t faces = village->face_count, smokes = village->smoke_count;
        while (bench_next_frame(bench)) {
            double ms[2];
            for (int32_t i = 0; i < 2; i++) {
                village->face_count = i ? faces : 0;
                village->smoke_count = i ? smokes : 0;
                glr_draw(&walk.frame);
                glr_finish();
                ms[i] = (double)glr_gpu_ms();
            }
            bench_sample_us(bench, (ms[1] - ms[0]) * US_PER_MS);
        }
        bench_note(bench, glr_renderer_short());
    }
    walk_close(&walk);
}

static bool walk_open(Walk *walk) {
    const SceneConfig config = {
        .def = scene_find("island"), .sim = { .seed = 7 }, .view = VIEW_WORLD, .cells_per_metre = 16
    };
    if (!scene_init(&walk->scene, &config) || !look_scene_init(&walk->look)) {
        return false;
    }
    sim_place_hero(&walk->scene.sim, walk->scene.sim.village.middle_m);
    scene_start_at(&walk->scene, SOLSTICE_DAY, 0);
    orbit_come_to(&walk->scene.orbit, walk->scene.sim.world.ents[walk->scene.marker].pos);
    walk->scene.orbit.distance_m = walk->scene.orbit.prev_distance_m = ZOOMED_OUT_M;
    return true;
}

static bool walk_open_gl(Walk *walk, Bench *bench) {
    if (!hidden_gl_display_available()) {
        bench_skip(bench, "no display");
        return false;
    }
    if (!atlas_init(&walk->atlas, CELL_W, CELL_H) ||
        !grid_init(&walk->hud, FB_W / CELL_W, FB_H / CELL_H)) {
        return false;
    }
    glr_frame_push(&walk->frame, &walk->hud, &walk->atlas, (Vec2){ 0, 0 }, true);
    walk->frame.look = &walk->look;
    walk->gl_open = hidden_gl_open((FramebufferSize){ FB_W, FB_H }, &walk->frame);
    return walk->gl_open && glr_has_look();
}

static void walk_close(Walk *walk) {
    if (walk->gl_open) {
        hidden_gl_close();
    }
    grid_free(&walk->hud);
    atlas_free(&walk->atlas);
    look_scene_shutdown(&walk->look);
    scene_shutdown(&walk->scene);
}

static void collect(Walk *walk) {
    const LookFrom from = {
        &walk->scene.sim,   &walk->scene.orbit,    &walk->scene.eye, NIGHT_DARK, 1,
        (float)FB_W / FB_H, walk->scene.def->dress
    };
    look_scene_collect(&walk->look, &from);
}
