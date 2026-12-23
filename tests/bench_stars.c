#include "bench.h"

#include "scene.h"
#include "settings.h"

#define STARS_BUDGET_US 120
#define FULLEST_SKY_DAY 290 /* no moon, and the Milky Way across the whole screen */
#define FULLEST_SKY_HOUR 23

BENCH(stars_draw_side, "stars_draw_side (fullest sky of the year)", BENCH_PART, STARS_BUDGET_US) {
    Settings settings;
    Scene scene;
    ViewOut out;
    settings_defaults(&settings);
    const SceneConfig config = { .sim = { .seed = settings.seed },
                                 .view = VIEW_SIDE,
                                 .cells_per_metre = settings.cells_per_metre };
    if (!scene_init(&scene, &config)) {
        return; /* timed nothing: the run fails */
    }
    scene_start_at(&scene, FULLEST_SKY_DAY, FULLEST_SKY_HOUR * CLOCK_HOUR_S);
    if (view_out_init(&out, settings.fb_w / settings.cell_w, settings.fb_h / settings.cell_h)) {
        const Vec3 feet = scene.sim.world.ents[scene.marker].pos;
        const Camera camera = { feet, feet, settings.cells_per_metre };
        const ViewScene seen = { .sim = &scene.sim, .camera = &camera, .alpha = 1, .focus = feet };
        const ViewFrame frame = view_frame_make(VIEW_SIDE, &seen, &out.world);
        const Input idle = input_neutral();
        while (bench_next_frame(bench)) {
            scene_step(&scene, &idle);
            grid_clear(&out.sky);
            bench_begin(bench);
            stars_draw_side(&scene.sim.stars, star_time_at(&scene.sim.clock, &scene.sim.sky),
                            &frame, &out);
            bench_end(bench);
        }
        view_out_free(&out);
    }
    scene_shutdown(&scene);
}
