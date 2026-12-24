/* The herd of the deer scene: a step in peace, a step in flight, and its form for a picture. */
#include "bench.h"

#include "deer_mesh.h"
#include "scene.h"

#define STEP_BUDGET_US 60
#define MESH_BUDGET_US 700

static DeerSurroundings around_of(const Sim *sim) {
    return (DeerSurroundings){ .land = sim_land(sim),
                               .colliders = &sim->colliders,
                               .wind = &sim->wind,
                               .her = &sim->world.ents[sim->hero_entity],
                               .daylight = 1,
                               .dt_s = SIM_DT_S };
}

static void run_steps(Bench *bench, const Vec2 *fears_m) {
    static Scene scene;
    const SceneConfig config = { .def = scene_find("deer"), .sim = { .seed = 7 } };
    if (!scene_init(&scene, &config)) {
        return;
    }
    Sim *sim = &scene.sim;
    const DeerSurroundings around = around_of(sim);
    while (bench_next_frame(bench)) {
        if (fears_m) {
            deer_frighten(&sim->deer, *fears_m);
        }
        bench_begin(bench);
        deer_step(&sim->deer, &sim->bodies, &around);
        bench_end(bench);
    }
    scene_shutdown(&scene);
}

BENCH(deer_step, "deer_step (7 graze)", BENCH_PART, STEP_BUDGET_US) {
    run_steps(bench, NULL);
}

BENCH(deer_step_flight, "deer_step (7 flee)", BENCH_PART, STEP_BUDGET_US) {
    run_steps(bench, &(Vec2){ 60, 40 });
}

BENCH(deer_mesh, "deer_mesh_add (7 deer)", BENCH_PART, MESH_BUDGET_US) {
    static Scene scene;
    static SolidMesh mesh;
    const SceneConfig config = { .def = scene_find("deer"), .sim = { .seed = 7 } };
    if (scene_init(&scene, &config) && mesh_init(&mesh, DEER_MESH_VERTICES, DEER_MESH_INDICES, 1)) {
        while (bench_next_frame(bench)) {
            mesh_clear(&mesh);
            bench_begin(bench);
            for (int32_t i = 0; i < scene.sim.deer.count; i++) {
                deer_mesh_add(&mesh, &scene.sim.deer.deer[i], (Vec3){ 60, 60, 0 }, 0.5f);
            }
            bench_end(bench);
        }
    }
    mesh_shutdown(&mesh);
    scene_shutdown(&scene);
}
