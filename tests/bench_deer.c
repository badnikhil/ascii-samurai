/* The herd of the deer scene: a step in peace, a step in flight, and its pipes for a picture. */
#include "bench.h"

#include "deer_mesh.h"
#include "scene.h"

#define STEP_BUDGET_US 60
#define PIPES_BUDGET_US 20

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

BENCH(deer_step, "deer_step (6 graze)", BENCH_PART, STEP_BUDGET_US) {
    run_steps(bench, NULL);
}

BENCH(deer_step_flight, "deer_step (6 flee)", BENCH_PART, STEP_BUDGET_US) {
    run_steps(bench, &(Vec2){ 60, 40 });
}

BENCH(deer_pipes, "deer_pipes (6 deer)", BENCH_PART, PIPES_BUDGET_US) {
    static Scene scene;
    static DeerPipe pipes[DEER_PIPES];
    const SceneConfig config = { .def = scene_find("deer"), .sim = { .seed = 7 } };
    if (!scene_init(&scene, &config)) {
        return;
    }
    while (bench_next_frame(bench)) {
        bench_begin(bench);
        for (int32_t i = 0; i < scene.sim.deer.count; i++) {
            deer_pipes(&scene.sim.deer.deer[i], i, (Vec3){ 60, 60, 0 }, 0.5f, pipes);
        }
        bench_keep(&pipes);
        bench_end(bench);
    }
    scene_shutdown(&scene);
}
