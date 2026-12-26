/* Twelve villagers walking: their part of the simulation step, and their figures in the picture. */
#include "bench.h"

#include "sim.h"
#include "villager_mesh.h"

/* 12 of her gait, at 1 to 2 us each, and as much again for where they go */
#define STEP_BUDGET_US 60
#define MESH_BUDGET_US 400

static bool hamlet_init(Sim *sim);

BENCH(villagers_step, "villagers, 12 walking", BENCH_PART, STEP_BUDGET_US) {
    Sim sim;
    if (!hamlet_init(&sim)) {
        return; /* timed nothing: the run fails */
    }
    const VillagersAround around = { .ground = { &sim.terrain, &sim.colliders },
                                     .bodies = &sim.bodies,
                                     .dt_s = SIM_DT_S };
    while (bench_next_frame(bench)) {
        bench_begin(bench);
        villagers_walk(&sim.villagers, &around);
        villagers_feel(&sim.villagers, &around);
        villagers_pose(&sim.villagers, &around);
        bench_end(bench);
    }
    sim_shutdown(&sim);
}

BENCH(villager_mesh_add, "villager_mesh_add, 12 of them", BENCH_PART, MESH_BUDGET_US) {
    Sim sim;
    SolidMesh mesh;
    if (!hamlet_init(&sim)) {
        return;
    }
    if (mesh_init(&mesh, VILLAGER_VERTICES, VILLAGER_INDICES, 1)) {
        while (bench_next_frame(bench)) {
            mesh_clear(&mesh);
            bench_begin(bench);
            for (int32_t i = 0; i < sim.villagers.count; i++) {
                villager_mesh_add(&mesh, &sim.villagers.all[i], (Vec3){ 0, 0, 0 }, 0.5f);
            }
            bench_end(bench);
        }
        mesh_shutdown(&mesh);
    }
    sim_shutdown(&sim);
}

static bool hamlet_init(Sim *sim) {
    static const Vec2 WAY[] = { { 20, 20 }, { 60, 60 }, { 20, 60 } };
    if (!sim_init(sim, &(SimConfig){ .seed = 7 })) {
        return false;
    }
    for (int32_t i = 0; i < VILLAGERS_MAX; i++) {
        const VillagerSpawn one = { .kind = (VillagerKind)(i % VILLAGER_KINDS),
                                    .at_m = { 20 + 3 * (float)i, 40 },
                                    .path = { WAY, 3 } };
        if (!sim_add_villager(sim, &one)) {
            sim_shutdown(sim);
            return false;
        }
        sim->villagers.all[i].does = VILLAGER_WALKS;
        sim->villagers.all[i].left_s = 1e6f;
    }
    return true;
}
