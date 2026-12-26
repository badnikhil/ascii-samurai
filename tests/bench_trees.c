/* The trees in the thickest part of the forest of the default island: how they swing, what the
 * processor collects of them for a picture, and what the card takes for them alone. */
#include "bench.h"

#include <string.h>

#include "glr.h"
#include "hidden_gl.h"
#include "look_scene.h"
#include "scene.h"

#define FB_W 1920
#define FB_H 1080
#define CELL_W 12
#define CELL_H 24
#define US_PER_MS 1e3
#define THICKEST 3 /* the place of scene forest */
#define SWAY_BUDGET_US 40
#define COLLECT_BUDGET_US 700
#define GPU_BUDGET_US 1500

typedef struct {
    Scene scene;
    LookScene look;
    Atlas atlas;
    Grid hud;
    GlrFrame frame;
    bool gl_open;
} Forest;

static bool forest_open(Forest *forest);
static bool forest_open_gl(Forest *forest, Bench *bench);
static void forest_close(Forest *forest);
static void collect(Forest *forest);
static double gpu_ms_of(Forest *forest);

BENCH(trees_step, "trees_step (thickest forest)", BENCH_PART, SWAY_BUDGET_US) {
    static Forest forest;
    if (forest_open(&forest)) {
        Sim *sim = &forest.scene.sim;
        const Vec2 at = forest.scene.def->places[THICKEST].at_m;
        while (bench_next_frame(bench)) {
            bench_begin(bench);
            trees_step(&sim->trees, &sim->wind, at, SIM_DT_S);
            bench_end(bench);
        }
    }
    forest_close(&forest);
}

BENCH(look_trees_collect, "look_trees_collect (thickest forest)", BENCH_PART, COLLECT_BUDGET_US) {
    static Forest forest;
    if (forest_open(&forest)) {
        collect(&forest); /* once untimed: that makes the shapes */
        const Sim *sim = &forest.scene.sim;
        const TreesSeen seen = { .trees = &sim->trees,
                                 .camera = &forest.look.camera,
                                 .origin = forest.look.origin,
                                 .about = forest.scene.orbit.follow,
                                 .to_light = forest.look.light.to_light,
                                 .aspect = (float)FB_W / FB_H,
                                 .alpha = 1,
                                 .day_of_year = 172 };
        while (bench_next_frame(bench)) {
            bench_begin(bench);
            look_trees_collect(&forest.look.trees, &seen);
            bench_end(bench);
        }
    }
    forest_close(&forest);
}

/* the picture with them less the picture without, frame by frame */
BENCH(trees_gpu, "trees gpu (thickest forest)", BENCH_PART, GPU_BUDGET_US) {
    static Forest forest;
    if (forest_open(&forest) && forest_open_gl(&forest, bench)) {
        const Input still = input_neutral();
        LookTrees *trees = &forest.look.trees;
        while (bench_next_frame(bench)) {
            scene_step(&forest.scene, &still);
            collect(&forest);
            const double with_ms = gpu_ms_of(&forest);
            TreeParts *const all[] = { &trees->clouds,         &trees->wood,
                                       &trees->cast_clouds[0], &trees->cast_wood[0],
                                       &trees->cast_clouds[1], &trees->cast_wood[1],
                                       &trees->signed_wood[0], &trees->signed_wood[1],
                                       &trees->signed_wood[2], &trees->signed_wood[3],
                                       &trees->far_clouds };
            for (int32_t i = 0; i < 11; i++) {
                all[i]->count = 0;
            }
            memset(trees->by_pattern, 0, sizeof trees->by_pattern);
            bench_sample_us(bench, (with_ms - gpu_ms_of(&forest)) * US_PER_MS);
        }
        bench_note(bench, glr_renderer_short());
    }
    forest_close(&forest);
}

static double gpu_ms_of(Forest *forest) {
    glr_draw(&forest->frame);
    glr_finish();
    return (double)glr_gpu_ms();
}

static bool forest_open(Forest *forest) {
    const SceneConfig config = {
        .def = scene_find("forest"), .sim = { .seed = 7 }, .view = VIEW_WORLD, .cells_per_metre = 16
    };
    if (!scene_init(&forest->scene, &config) || !look_scene_init(&forest->look)) {
        return false;
    }
    Input go = input_neutral();
    go.pressed[ACT_DEBUG_PLACE_1 + THICKEST] = true;
    scene_step(&forest->scene, &go);
    scene_start_at(&forest->scene, 172, 14 * 3600);
    return true;
}

static bool forest_open_gl(Forest *forest, Bench *bench) {
    if (!hidden_gl_display_available()) {
        bench_skip(bench, "no display");
        return false;
    }
    if (!atlas_init(&forest->atlas, CELL_W, CELL_H) ||
        !grid_init(&forest->hud, FB_W / CELL_W, FB_H / CELL_H)) {
        return false;
    }
    glr_frame_push(&forest->frame, &forest->hud, &forest->atlas, (Vec2){ 0, 0 }, true);
    forest->frame.look = &forest->look;
    forest->gl_open = hidden_gl_open((FramebufferSize){ FB_W, FB_H }, &forest->frame);
    return forest->gl_open && glr_has_look();
}

static void forest_close(Forest *forest) {
    if (forest->gl_open) {
        hidden_gl_close();
    }
    grid_free(&forest->hud);
    atlas_free(&forest->atlas);
    look_scene_shutdown(&forest->look);
    scene_shutdown(&forest->scene);
}

static void collect(Forest *forest) {
    const LookFrom from = {
        &forest->scene.sim, &forest->scene.orbit,    &forest->scene.eye, NIGHT_DARK, 1,
        (float)FB_W / FB_H, forest->scene.def->dress
    };
    look_scene_collect(&forest->look, &from);
}
