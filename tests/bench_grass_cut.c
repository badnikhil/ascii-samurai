/* What it costs to cut grass: her blade through the thick of it, the tops in the air, a quarter of
 * a day of growing over the whole awake ground. */
#include "bench.h"

#include <string.h>

#include "grass_cut.h"
#include "grass_fixture.h"
#include "grass_growth.h"
#include "sim.h"

#define CUT_BUDGET_US 20
#define FLYING 200 /* the tops of two of her blows */
#define FLYING_BUDGET_US 40
#define TICK_BUDGET_US 2000 /* once in 6 minutes of play */
#define TALL_CM 90
#define STUBBLE_CM 25

static const Vec2 HER = { 64, 64 };

static bool field_init(Sim *sim, uint8_t length_cm);
static void stand_again(Grass *grass);
static BladeCut low_blow(void);

/* the fastest step of a low cut, each time into grass that has not been cut */
BENCH(grass_cut, "grass_cut 4 sweeps + growth", BENCH_PART, CUT_BUDGET_US) {
    static Sim sim;
    if (field_init(&sim, TALL_CM)) {
        while (bench_next_frame(bench)) {
            stand_again(&sim.grass);
            clock_step(&sim.clock); /* it began on a tick of growth, which has a line of its own */
            BladeCut cut = low_blow();
            bench_begin(bench);
            grass_step_cuts(&sim.grass, &cut, &sim.terrain, &sim.clippings);
            grass_step_growth(&sim.grass, &sim.clock);
            bench_end(bench);
        }
    }
    sim_shutdown(&sim);
}

BENCH(clippings, "clippings_step (200 in the air)", BENCH_PART, FLYING_BUDGET_US) {
    static Sim sim;
    if (field_init(&sim, TALL_CM)) {
        while (bench_next_frame(bench)) {
            for (int32_t i = 0; i < FLYING; i++) {
                Clipping piece = { .at = { HER.x, HER.y + 0.01f * (float)i, 1.5f },
                                   .way = { 0, 0, 1 },
                                   .length_m = 0.4f };
                clipping_strike(&piece, (Vec3){ 15, 5, 0 });
                clippings_add(&sim.clippings, &piece);
            }
            sim.clippings.first_flying = sim.clippings.made - FLYING;
            bench_begin(bench);
            clippings_step(&sim.clippings, &sim.wind, &sim.terrain, SIM_DT_S);
            bench_end(bench);
        }
    }
    sim_shutdown(&sim);
}

BENCH(grass_growth, "grass growth, one tick (49k cells cut)", BENCH_OFF_FRAME, TICK_BUDGET_US) {
    static Sim sim;
    if (field_init(&sim, STUBBLE_CM)) {
        const int32_t cells = sim.ground.cols * sim.ground.rows;
        clock_set_time_scale(&sim.clock, 6 * CLOCK_HOUR_S * SIM_HZ); /* a tick in every step */
        while (bench_next_frame(bench)) {
            memset(sim.grass.length_cm, STUBBLE_CM, (size_t)cells);
            clock_step(&sim.clock);
            bench_begin(bench);
            grass_step_growth(&sim.grass, &sim.clock);
            bench_end(bench);
        }
    }
    sim_shutdown(&sim);
}

static bool field_init(Sim *sim, uint8_t length_cm) {
    if (!sim_init(sim, &(SimConfig){ .seed = 7 })) {
        return false; /* timed nothing: the run fails */
    }
    plant_evenly(&sim->grass, length_cm, TALL_CM);
    sim->grass.is_sown = true;
    ground_step(&sim->ground, HER, &sim->clock);
    grass_step(&sim->grass, SIM_DT_S);
    return true;
}

/* only what she can reach: to write the whole island would time a cold cache */
static void stand_again(Grass *grass) {
    const GroundRect near =
        ground_rect_covering((Vec2){ HER.x - 2, HER.y - 2 }, (Vec2){ HER.x + 2, HER.y + 2 });
    for (int32_t iy = near.iy0; iy < near.iy1; iy++) {
        memset(grass->length_cm + ground_index(grass->grid, near.ix0, iy), TALL_CM,
               (size_t)(near.ix1 - near.ix0));
    }
}

static BladeCut low_blow(void) {
    const Vec3 hilt = { HER.x + 0.7f, HER.y, 0.38f };
    const Vec3 edge = { -0.35f, 0.94f, 0 };
    const BladeLine from = { hilt, { hilt.x + 0.69f, hilt.y + 0.09f, 0.26f } };
    const BladeLine to = { { hilt.x, hilt.y + 0.08f, 0.38f },
                           { hilt.x + 0.56f, hilt.y + 0.48f, 0.26f } };
    BladeWay way = { .edge_from = edge,
                     .edge_to = edge,
                     .vel_base = { 0, 5, 0 },
                     .vel_tip = { -8, 23, 0 },
                     .energy_j = 95,
                     .dt_s = SIM_DT_S };
    blade_way_through(&way, &from, &to);
    BladeCut cut;
    cut_along(&cut, &way);
    return cut;
}
