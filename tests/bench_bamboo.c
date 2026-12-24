/* The bamboo in the thickest part of the island's grove, in the wind: a step of all awake culms,
 * what is collected of them for a picture, and what planting costs once. */
#include "bench.h"

#include "look_bamboo.h"
#include "sim.h"

#define STEP_BUDGET_US 150.0
#define COLLECT_BUDGET_US 150.0

static const Vec2 THICKEST_M = { 452, 440 };

static bool grove_open(Sim *sim);

BENCH(bamboo_step, "bamboo_step (grove)", BENCH_PART, STEP_BUDGET_US) {
    static Sim sim;
    if (grove_open(&sim)) {
        while (bench_next_frame(bench)) {
            wind_step(&sim.wind, THICKEST_M, (Vec2){ 8, 0 }, SIM_DT_S);
            bench_begin(bench);
            bamboo_step(&sim.bamboo, &sim.wind, THICKEST_M, SIM_DT_S);
            bench_end(bench);
        }
    }
    sim_shutdown(&sim);
}

BENCH(look_bamboo_collect, "look_bamboo_collect (40 m)", BENCH_PART, COLLECT_BUDGET_US) {
    static Sim sim;
    LookBamboo look = { 0 };
    if (grove_open(&sim) && look_bamboo_init(&look)) {
        const Vec3 her = { THICKEST_M.x, THICKEST_M.y, 4 };
        const BambooSight sight = {
            .camera = { .eye = { her.x, her.y - 25, her.z + 31 },
                        .fwd = { 0, 0.62f, -0.78f },
                        .right = { 1, 0, 0 },
                        .up = { 0, 0.78f, 0.62f } },
            .across = 0.29f,
            .over = 0.16f,
            .her = her,
            .to_light = { 0.4f, -0.5f, 0.77f },
            .shadow_near_m = 5.5f,
        };
        while (bench_next_frame(bench)) {
            bench_begin(bench);
            look_bamboo_collect(&look, &sim.bamboo, &sight);
            bench_end(bench);
        }
    }
    look_bamboo_shutdown(&look);
    sim_shutdown(&sim);
}

static bool grove_open(Sim *sim) {
    return sim_init(sim, &(SimConfig){ .seed = 7, .ground = SIM_GROUND_ISLAND });
}
