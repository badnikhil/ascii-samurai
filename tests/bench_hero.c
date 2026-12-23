/* Her gait in the simulation step and her figure in the picture, both walking. */
#include "bench.h"

#include "scene.h"
#include "settings.h"

#define GAIT_BUDGET_US 10
#define TOPDOWN_BUDGET_US 350 /* her characters are 2x4 pixels: 2.25 times those of a figure */
#define SIDE_BUDGET_US 350
#define CLOSE_BUDGET_US 500 /* twice the zoom: four times the cells */

static void time_figure(Bench *bench, ViewKind view, float cells_per_metre);

BENCH(hero_gait_step, "hero_gait_step", BENCH_PART, GAIT_BUDGET_US) {
    Terrain ground;
    HeroGait gait;
    if (!terrain_init(&ground, 128, 128)) {
        return; /* timed nothing: the run fails */
    }
    HeroMotion motion = { .pos = { 10, 50, 0 }, .vel = { 1.35f, 0, 0 }, .grounded = true };
    hero_gait_stand(&gait, &motion, &ground);
    while (bench_next_frame(bench)) {
        motion.pos.x += motion.vel.x * SIM_DT_S;
        bench_begin(bench);
        hero_gait_step(&gait, &motion, &ground, SIM_DT_S);
        bench_end(bench);
    }
    terrain_shutdown(&ground);
}

BENCH(hero_draw_topdown, "hero_draw topdown, 16 cells/m", BENCH_PART, TOPDOWN_BUDGET_US) {
    time_figure(bench, VIEW_TOPDOWN, 16);
}

BENCH(hero_draw_side, "hero_draw side, 16 cells/m", BENCH_PART, SIDE_BUDGET_US) {
    time_figure(bench, VIEW_SIDE, 16);
}

BENCH(hero_draw_close, "hero_draw side, 32 cells/m", BENCH_PART, CLOSE_BUDGET_US) {
    time_figure(bench, VIEW_SIDE, 32);
}

static void time_figure(Bench *bench, ViewKind view, float cells_per_metre) {
    Settings settings;
    Scene scene;
    ViewOut out;
    settings_defaults(&settings);
    SceneConfig config = { scene_find("hero"), { .seed = settings.seed }, view, cells_per_metre };
    if (!scene_init(&scene, &config)) {
        return; /* timed nothing: the run fails */
    }
    if (view_out_init(&out, settings.fb_w / settings.cell_w, settings.fb_h / settings.cell_h)) {
        const Input east = { .move = { 1, 0 } };
        while (bench_next_frame(bench)) {
            scene_step(&scene, &east);
            const Vec3 feet = scene.sim.world.ents[scene.marker].pos;
            const Camera camera = { feet, feet, cells_per_metre };
            const ViewScene shown = {
                .sim = &scene.sim, .camera = &camera, .alpha = 1, .focus = feet
            };
            const ViewFrame frame = view_frame_make(view, &shown, &out.world);
            grid_clear(&out.hero);
            bench_begin(bench);
            view_draw_hero(&shown, &frame, &out);
            bench_end(bench);
        }
        view_out_free(&out);
    }
    scene_shutdown(&scene);
}
