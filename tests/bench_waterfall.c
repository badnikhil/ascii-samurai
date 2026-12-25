/* What the waterfall costs the processor: in every step while she stands under it, and once at the
 * start of the game. */
#include "bench.h"

#include "fall_sound.h"
#include "scene.h"
#include "terrain_island.h"

#define STEP_BUDGET_US 50.0
#define MAKE_BUDGET_US 400000.0
#define STEP_RUNS 50

BENCH(waterfall_step, "waterfall, under it", BENCH_PART, STEP_BUDGET_US) {
    static Scene scene;
    const SceneConfig config = { .def = scene_find("waterfall"),
                                 .sim = { .seed = 7 },
                                 .view = VIEW_WORLD,
                                 .cells_per_metre = 16 };
    if (!scene_init(&scene, &config)) {
        return;
    }
    const FallWater water = sim_fall_water(&scene.sim);
    const Vec2 under = waterfall_world(water.fall, (Vec2){ 1.6f, 0 });
    const Vec3 feet = { under.x, under.y, water.fall->level_m - 0.6f };
    const Ears ears = { { feet.x, feet.y, feet.z + HERO_HEIGHT_M }, { 0.866f, -0.5f } };
    while (bench_next_frame(bench)) {
        const Stopwatch watch = stopwatch_start();
        for (int32_t i = 0; i < STEP_RUNS; i++) {
            SoundBed roar, hiss;
            float load_n = fall_weight_n(&water, feet, HERO_RADIUS_M, HERO_HEIGHT_M);
            fall_carry_bodies(&water, &scene.sim.bodies, SIM_DT_S);
            fall_sound_hear(&water, &ears, &roar, &hiss);
            bench_keep(&load_n);
            bench_keep(&hiss);
        }
        bench_sample_us(bench, stopwatch_elapsed_us(watch) / STEP_RUNS);
    }
    scene_shutdown(&scene);
}

BENCH(waterfall_make, "waterfall_make", BENCH_OFF_FRAME, MAKE_BUDGET_US) {
    static Waterfall fall;
    static FallRock rock;
    static FallFlow flow;
    Terrain terrain;
    Biomes biomes;
    const PlacesConfig places = { 7, { ISLAND_HOME_X_M, ISLAND_HOME_Y_M } };
    if (!terrain_generate(&terrain, 7) || !biomes_make(&biomes, &terrain, &places)) {
        return;
    }
    const Stopwatch watch = stopwatch_start();
    waterfall_make(&fall, &terrain, &biomes);
    fall_rock_make(&rock, &fall, &terrain);
    fall_flow_make(&flow, &fall, &rock);
    const double run_us = stopwatch_elapsed_us(watch);
    while (fall.is_there && bench_next_frame(bench)) {
        bench_sample_us(bench, run_us);
    }
    bench_note(bench, "one run in both columns");
    biomes_free(&biomes);
    terrain_shutdown(&terrain);
}
