/* What her fight costs the processor in a step. */
#include "bench.h"

#include "fight_world.h"
#include "sim.h"

#define FIGHT_BUDGET_US 1500
#define WORLD_BUDGET_US 300
#define FIGHT_LASTS_FRAMES (24 * SIM_HZ)
#define RING_FRAMES 90

static bool bank(Sim *sim) {
    if (!sim_init(sim, &(SimConfig){ .seed = 7 })) {
        return false;
    }
    sim_set_hero(sim, world_add_entity(&sim->world, (Vec3){ 0 }, HERO_RADIUS_M, HERO_HEIGHT_M));
    return true;
}

BENCH(duel_step, "duel_step, she and three men", BENCH_PART, FIGHT_BUDGET_US) {
    static Sim sim;
    if (bank(&sim)) {
        for (int32_t frame = 0; bench_next_frame(bench); frame++) {
            if (frame % FIGHT_LASTS_FRAMES == 0) {
                sim_begin_duel(&sim, 1, (Vec2){ 60, 64 }, (Vec2){ 1, 0 });
            }
            bench_begin(bench);
            const HerParts her = { &sim.gait.body, &sim.sword, &sim.sit, &sim.thrown, &sim.outfit };
            duel_step(&sim.duel, &sim.terrain, &her, &sim.bandits, SIM_DT_S);
            bench_end(bench);
        }
    }
    sim_shutdown(&sim);
}

/* the dearest case: a ring under way, and the whole litter to look through */
BENCH(fight_world_step, "fight_world_step, a ring runs", BENCH_PART, WORLD_BUDGET_US) {
    static Sim sim;
    if (bank(&sim)) {
        sim.grass.is_sown = true;
        const WorldParts parts = { &sim.grass, &sim.clippings, &sim.terrain };
        for (int32_t i = 0; i < CLIPPINGS_MAX; i++) {
            const float turn = 0.7f * (float)i, far_m = 8.0f * (float)i / CLIPPINGS_MAX;
            clippings_add(&sim.clippings, &(Clipping){ .at = { 64 + far_m * cosf(turn),
                                                               64 + far_m * sinf(turn), 0.02f },
                                                       .way = { 1, 0, 0 },
                                                       .length_m = 0.1f,
                                                       .down_s = 1 });
        }
        for (int32_t frame = 0; bench_next_frame(bench); frame++) {
            const TaleSign sign = {
                frame % RING_FRAMES == 0 ? SIGN_RING : SIGN_NONE, { 64, 64, 0 }, { 64, 64, 0 }, 1
            };
            bench_begin(bench);
            fight_world_step(&sim.fight_world, &parts, &sign, SIM_DT_S);
            bench_end(bench);
        }
    }
    sim_shutdown(&sim);
}
