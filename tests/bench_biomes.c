/* The map of the island is made once, at start-up, after the island. Here again and again on the
 * same land: that digs the beds deeper each time, but takes as long. */
#include "bench.h"

#include "biomes.h"
#include "terrain_island.h"

#define MAKE_BUDGET_US 300000.0
#define MAKE_RUNS 3

BENCH(biomes_make, "biomes_make 1024^2", BENCH_OFF_FRAME, MAKE_BUDGET_US) {
    const PlacesConfig config = { 7, { ISLAND_HOME_X_M, ISLAND_HOME_Y_M } };
    Terrain terrain;
    if (!terrain_generate(&terrain, config.seed)) {
        return; /* timed nothing: the run fails */
    }
    Stopwatch watch = stopwatch_start();
    int32_t made = 0;
    for (int32_t i = 0; i < MAKE_RUNS; i++) {
        Biomes biomes;
        made += biomes_make(&biomes, &terrain, &config);
        biomes_free(&biomes);
    }
    const double run_us = stopwatch_elapsed_us(watch) / MAKE_RUNS;
    while (made == MAKE_RUNS && bench_next_frame(bench)) {
        bench_sample_us(bench, run_us);
    }
    bench_note(bench, "mean of 3 runs in both columns");
    terrain_shutdown(&terrain);
}
