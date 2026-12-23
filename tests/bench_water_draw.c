/* The water over her in the side view: 1920x1080, 16 cells per metre, up to her chest in the sea.
 */
#include "bench.h"

#include "scene.h"
#include "water_draw.h"

#define SCREEN_COLS 320
#define SCREEN_ROWS 90
#define WATER_BUDGET_US 50.0

static const Vec2 IN_THE_SEA = { 511, 197.5f };

BENCH(water_draw, "water over her (side, in the sea)", BENCH_PART, WATER_BUDGET_US) {
    static Scene scene;
    ViewOut out = { 0 };
    const SceneConfig config = { scene_find("island"), { .seed = 7 }, VIEW_SIDE, 16 };
    if (!scene_init(&scene, &config)) {
        return; /* timed nothing: the run fails */
    }
    sim_place_hero(&scene.sim, IN_THE_SEA);
    const Entity *her = &scene.sim.world.ents[scene.marker];
    camera_come_to_rest(&scene.camera, VIEW_SIDE, her->pos.z);
    if (view_out_init(&out, SCREEN_COLS, SCREEN_ROWS)) {
        const Camera camera = { her->pos, her->pos, 16 };
        const ViewScene seen = {
            .sim = &scene.sim, .camera = &camera, .alpha = 1, .focus = her->pos
        };
        const ViewFrame frame = view_frame_make(VIEW_SIDE, &seen, &out.world);
        view_draw(VIEW_SIDE, &seen, &out);
        while (bench_next_frame(bench)) { /* over the same picture again: it is the same work */
            bench_begin(bench);
            water_draw_side(&scene.sim.terrain, &frame, &out);
            bench_end(bench);
        }
    }
    view_out_free(&out);
    scene_shutdown(&scene);
}
