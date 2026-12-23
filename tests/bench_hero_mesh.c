/* Her mesh for one picture, walking in the wind, with the letters of the usual camera distance. */
#include "bench.h"

#include "hero_mesh.h"
#include "scene.h"
#include "scene_list.h"
#include "settings.h"

#define MESH_BUDGET_US 350
#define USUAL_LETTERS 0.71f /* look_scene.c, for a camera 4.7 m away */

BENCH(hero_mesh_add, "hero_mesh_add (walking, 4.7 m away)", BENCH_PART, MESH_BUDGET_US) {
    Settings settings;
    Scene scene;
    SolidMesh mesh;
    settings_defaults(&settings);
    const SceneConfig config = { scene_find("hero"), { .seed = settings.seed }, VIEW_SIDE, 16 };
    if (!scene_init(&scene, &config)) {
        return; /* timed nothing: the run fails */
    }
    if (mesh_init(&mesh, 24000, 130000, 60000)) {
        const Input east = { .move = { 1, 0 } };
        const HeroFigure her = { &scene.sim.gait, &scene.sim.outfit, &scene.sim.sword };
        mesh_scale_letters(&mesh, USUAL_LETTERS);
        while (bench_next_frame(bench)) {
            scene_step(&scene, &east);
            mesh_clear(&mesh);
            bench_begin(bench);
            hero_mesh_add(&mesh, &her, (Vec3){ 0, 0, 0 }, 1);
            bench_end(bench);
        }
        mesh_shutdown(&mesh);
    }
    scene_shutdown(&scene);
}
