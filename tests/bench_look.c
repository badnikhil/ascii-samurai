/* The 3D view in the meadow by night, she walks: what the processor collects for a picture and
 * hands to the card, and what the card takes. The two GL lines need a display. */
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
#define COLLECT_BUDGET_US 1500 /* she has 1000 of them */
#define SUBMIT_BUDGET_US 800
#define GPU_BUDGET_US 4500 /* she has 1500 of them */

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

BENCH(look_scene_collect, "look_scene_collect (meadow, walking)", BENCH_PART, COLLECT_BUDGET_US) {
    static Walk walk;
    const Input ahead = { .move = { 0, 1 }, .aim = { 0, 1 } };
    if (walk_open(&walk)) {
        while (bench_next_frame(bench)) {
            scene_step(&walk.scene, &ahead);
            bench_begin(bench);
            collect(&walk);
            bench_end(bench);
        }
    }
    walk_close(&walk);
}

BENCH(look_submit, "look upload + submit (meadow, walking)", BENCH_PART, SUBMIT_BUDGET_US) {
    static Walk walk;
    const Input ahead = { .move = { 0, 1 }, .aim = { 0, 1 } };
    if (walk_open(&walk) && walk_open_gl(&walk, bench)) {
        while (bench_next_frame(bench)) {
            scene_step(&walk.scene, &ahead);
            collect(&walk);
            bench_begin(bench);
            glr_draw(&walk.frame);
            bench_end(bench);
            glr_finish(); /* untimed, as in bench_glr.c */
        }
    }
    walk_close(&walk);
}

BENCH(look_gpu, "gpu 3D view (meadow, walking)", BENCH_PART, GPU_BUDGET_US) {
    static Walk walk;
    const Input ahead = { .move = { 0, 1 }, .aim = { 0, 1 } };
    if (walk_open(&walk) && walk_open_gl(&walk, bench)) {
        while (bench_next_frame(bench)) {
            scene_step(&walk.scene, &ahead);
            collect(&walk);
            glr_draw(&walk.frame);
            glr_finish();
            bench_sample_us(bench, (double)glr_gpu_ms() * US_PER_MS);
        }
        bench_note(bench, glr_renderer_short());
    }
    walk_close(&walk);
}

static bool walk_open(Walk *walk) {
    const SceneConfig config = {
        .def = scene_find("meadow"), .sim = { .seed = 7 }, .view = VIEW_WORLD, .cells_per_metre = 16
    };
    if (!scene_init(&walk->scene, &config) || !look_scene_init(&walk->look)) {
        return false;
    }
    scene_start_at(&walk->scene, SOLSTICE_DAY, 0);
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
