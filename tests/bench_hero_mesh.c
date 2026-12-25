/* Her mesh for one picture, walking in the wind. */
#include "bench.h"

#include "hero_mesh.h"
#include "scene.h"
#include "scene_list.h"
#include "settings.h"

#define MESH_BUDGET_US 350

BENCH(hero_mesh_add, "hero_mesh_add (walking)", BENCH_PART, MESH_BUDGET_US) {
    Settings settings;
    Scene scene;
    SolidMesh mesh;
    settings_defaults(&settings);
    const SceneConfig config = { scene_find("hero"), { .seed = settings.seed }, VIEW_SIDE, 16 };
    if (!scene_init(&scene, &config)) {
        return; /* timed nothing: the run fails */
    }
    if (mesh_init(&mesh, 46000, 260000, 1)) {
        static FormBones bones; /* as the 3D picture does it */
        const Input east = { .move = { 1, 0 } };
        const HeroFigure her = {
            &scene.sim.gait, &scene.sim.outfit, &scene.sim.sword, NULL, NULL, false
        };
        while (bench_next_frame(bench)) {
            scene_step(&scene, &east);
            bench_begin(bench);
            hero_mesh_add(&mesh, &her, (Vec3){ 0, 0, 0 }, 1, &bones, NULL);
            bench_end(bench);
        }
        mesh_shutdown(&mesh);
    }
    scene_shutdown(&scene);
}
