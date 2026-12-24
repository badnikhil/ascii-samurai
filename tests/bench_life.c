/* Koi and fireflies: what the step of the whole game pays for them when all are about. */
#include "bench.h"

#include "scene.h"

#define STEP_BUDGET_US 300.0
#define DAY 164

static bool open_at(Scene *scene, const char *name, double hour);

BENCH(koi_step, "koi_step (a pond by day)", BENCH_PART, STEP_BUDGET_US) {
    Scene scene;
    if (open_at(&scene, "lane", 11)) {
        Sim *sim = &scene.sim;
        const KoiAround around = { .sky = &sim->sky, .bodies = &sim->bodies, .water_c = 20 };
        while (bench_next_frame(bench)) {
            bench_begin(bench);
            koi_step(&sim->koi, &around, SIM_DT_S);
            bench_end(bench);
        }
    }
    scene_shutdown(&scene);
}

BENCH(fireflies_step, "fireflies_step (a good evening)", BENCH_PART, STEP_BUDGET_US) {
    Scene scene;
    if (open_at(&scene, "fireflies", 20.75)) {
        Sim *sim = &scene.sim;
        sim->atmosphere.temp_c = 21;
        sim->atmosphere.rain_rate_mm_h = 0;
        const FirefliesAround around = { .centre_m = { 42, 71 },
                                         .clock = &sim->clock,
                                         .sky = &sim->sky,
                                         .air = &sim->atmosphere,
                                         .wind = &sim->wind,
                                         .land = sim_land(sim),
                                         .grass = &sim->grass,
                                         .pond = &sim->koi.pond };
        while (bench_next_frame(bench)) {
            bench_begin(bench);
            fireflies_step(&sim->fireflies, &around, SIM_DT_S);
            bench_end(bench);
        }
    }
    scene_shutdown(&scene);
}

static bool open_at(Scene *scene, const char *name, double hour) {
    const SceneConfig config = { .def = scene_find(name),
                                 .sim = { .seed = 7 },
                                 .cells_per_metre = 16 };
    if (!scene_init(scene, &config)) {
        return false;
    }
    scene_start_at(scene, DAY, hour * 3600);
    return true;
}
