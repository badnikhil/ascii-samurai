/* What the three men cost the processor: their figures are laid anew for each picture. */
#include "bench.h"

#include "bandit_mesh.h"
#include "scene.h"

#define MESH_BUDGET_US 3000
#define FALL_BUDGET_US 1000
#define FALL_AGAIN_FRAMES 90

BENCH(bandits_mesh, "bandit_mesh_add, three men", BENCH_PART, MESH_BUDGET_US) {
    static Scene scene;
    static SolidMesh mesh;
    const SceneConfig config = { scene_find("bandits"), { .seed = 7 }, VIEW_TOPDOWN, 16 };
    if (scene_init(&scene, &config) && mesh_init(&mesh, BANDIT_VERTICES, BANDIT_INDICES, 1)) {
        while (bench_next_frame(bench)) {
            bench_begin(bench);
            mesh_clear(&mesh);
            for (int32_t i = 0; i < BANDIT_KINDS; i++) {
                bandit_mesh_add(&mesh, &scene.sim.bandits.all[i], (Vec3){ 64, 64, 0 }, 0.5f);
            }
            bench_end(bench);
        }
    }
    mesh_shutdown(&mesh);
    scene_shutdown(&scene);
}

BENCH(bandits_fall_step, "bandits_step, three men falling", BENCH_PART, FALL_BUDGET_US) {
    static Scene scene;
    const SceneConfig config = { scene_find("bandits"), { .seed = 7 }, VIEW_TOPDOWN, 16 };
    if (scene_init(&scene, &config)) {
        for (int32_t frame = 0; bench_next_frame(bench); frame++) {
            if (frame % FALL_AGAIN_FRAMES == 0) {
                scene.def->on_key(&scene.sim, 0);
                scene.def->on_key(&scene.sim, 3);
            }
            bench_begin(bench);
            bandits_step(&scene.sim.bandits, &scene.sim.terrain, (Vec2){ 2, 1 }, SIM_DT_S);
            bench_end(bench);
        }
    }
    scene_shutdown(&scene);
}
