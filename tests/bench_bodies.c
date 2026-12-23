/* bench of the body step: the 200-awake line of the frame budget, and the cost
 * per body with 1, 1 000 and 100 000 bodies flying, rolling and asleep */
#include "selftest.h"

#include <stdio.h>
#include <stdlib.h>

#include "bodies.h"
#include "platform.h"
#include "rng.h"

#define BENCH_HZ 60
#define BENCH_DT_S (1.0f / BENCH_HZ)
#define WARMUP_STEPS 10
#define BUDGET_BODIES 200
#define BUDGET_STEPS 120
#define BUDGET_US 25.0 /* the task's allowance for 200 awake bodies */
#define SCALING_STEPS 600
#define SCALING_BODY_STEPS 2000000 /* small pools are rerun until this many body steps are timed \
                                    */
#define STONE_RADIUS_M 0.03f
#define STONE_MASS_KG 0.3f
#define FLIGHT_HEIGHT_M 2000.0f /* ten seconds of fall with drag never reach the ground */
#define ROLL_SLOPE 0.05f        /* downhill to the east, with rolling resistance to match: */
#define ROLL_MPS 1.0f           /* the stones keep this speed for as long as the bench runs */
#define US_PER_S 1e6
#define NS_PER_S 1e9

typedef enum { STATE_FLYING, STATE_ROLLING, STATE_ASLEEP, STATE_COUNT } BenchState;

static const int32_t POOL_SIZES[] = { 1, 1000, 100000 };
static const SurfaceProps ROLL_FOREVER = { .friction = 1,
                                           .restitution = 0,
                                           .rolling_resistance = ROLL_SLOPE };

static void bench_budget_line(void);
static double ns_per_body_step(BenchState state, int32_t bodies, const Terrain *slope);
static double timed_steps_s(Bodies *b, const Terrain *terrain, const SurfaceQuery *surface);
static void fill_pool(Bodies *b, BenchState state, Rng *rng);
static BodySpawn thrown_at_the_hill(Rng *rng);

void bench_bodies_run(void) {
    bench_budget_line();
    Terrain *slope = malloc(sizeof *slope);
    if (!slope) {
        puts("  bodies: scaling bench skipped (out of memory)");
        return;
    }
    for (int32_t i = 0; i < TERRAIN_W * TERRAIN_H; i++) {
        slope->height[i] = -ROLL_SLOPE * (float)(i % TERRAIN_W);
    }
    puts(
        "  cpu  bodies_step, ns per body per step:    flying   rolling    asleep" /* BenchState */);
    for (size_t p = 0; p < sizeof POOL_SIZES / sizeof POOL_SIZES[0]; p++) {
        printf("         %7d bodies                    ", POOL_SIZES[p]);
        for (int32_t state = 0; state < STATE_COUNT; state++) {
            printf(" %9.2f", ns_per_body_step((BenchState)state, POOL_SIZES[p], slope));
        }
        putchar('\n');
    }
    free(slope);
}

/* 200 stones thrown at the engine's hill in air: bouncing, sliding and rolling, none asleep */
static void bench_budget_line(void) {
    World *hill = malloc(sizeof *hill);
    Bodies bodies;
    if (!hill || !bodies_init(&bodies, &(BodiesConfig){ BUDGET_BODIES, BODIES_AIR_DENSITY_KGM3 })) {
        puts("  bodies: budget bench skipped (out of memory)");
        free(hill);
        return;
    }
    world_init(hill, 1);
    SurfaceQuery soil = surface_uniform(&SURFACE_HARD_SOIL);
    Rng rng;
    rng_seed(&rng, 1);
    for (int32_t i = 0; i < BUDGET_BODIES; i++) {
        BodySpawn stone = thrown_at_the_hill(&rng);
        bodies_add(&bodies, &stone);
    }
    double mean_us = 0, worst_us = 0;
    for (int32_t step = -WARMUP_STEPS; step < BUDGET_STEPS; step++) {
        double t0 = platform_seconds();
        bodies_step(&bodies, &hill->terrain, &soil, BENCH_DT_S);
        double us = (platform_seconds() - t0) * US_PER_S;
        mean_us += step >= 0 ? us / BUDGET_STEPS : 0;
        worst_us = step >= 0 && us > worst_us ? us : worst_us;
    }
    printf("  cpu  bodies_step %d awake   mean %.4f  worst %.4f ms  (budget %.3f ms, %d still "
           "awake)\n",
           BUDGET_BODIES, mean_us / 1000, worst_us / 1000, BUDGET_US / 1000, bodies.awake_count);
    bodies_shutdown(&bodies);
    free(hill);
}

static double ns_per_body_step(BenchState state, int32_t bodies, const Terrain *slope) {
    SurfaceQuery surface = surface_uniform(&ROLL_FOREVER);
    Rng rng;
    rng_seed(&rng, 1);
    int32_t rounds = 1 + SCALING_BODY_STEPS / (bodies * SCALING_STEPS);
    double seconds = 0;
    for (int32_t round = 0; round < rounds; round++) {
        Bodies pool;
        if (!bodies_init(&pool, &(BodiesConfig){ bodies, BODIES_AIR_DENSITY_KGM3 })) {
            return 0;
        }
        fill_pool(&pool, state, &rng);
        seconds += timed_steps_s(&pool, slope, &surface);
        bodies_shutdown(&pool);
    }
    return seconds * NS_PER_S / ((double)rounds * bodies * SCALING_STEPS);
}

static double timed_steps_s(Bodies *b, const Terrain *terrain, const SurfaceQuery *surface) {
    for (int32_t step = 0; step < WARMUP_STEPS; step++) {
        bodies_step(b, terrain, surface, BENCH_DT_S);
    }
    double t0 = platform_seconds();
    for (int32_t step = 0; step < SCALING_STEPS; step++) {
        bodies_step(b, terrain, surface, BENCH_DT_S);
    }
    return platform_seconds() - t0;
}

/* spread over the terrain: flying high in air, rolling east at a steady speed, or at rest */
static void fill_pool(Bodies *b, BenchState state, Rng *rng) {
    for (int32_t i = 0; i < b->capacity; i++) {
        float x = 8 + 60 * rng_unit(rng), y = 8 + 110 * rng_unit(rng);
        BodySpawn stone = body_spawn_sphere((Vec3){ x, y, STONE_RADIUS_M - ROLL_SLOPE * x },
                                            STONE_RADIUS_M, STONE_MASS_KG);
        if (state == STATE_FLYING) {
            stone.pos.z += FLIGHT_HEIGHT_M;
            stone.vel_mps = (Vec3){ 20 * rng_unit(rng) - 10, 20 * rng_unit(rng) - 10, 0 };
        } else if (state == STATE_ROLLING) {
            stone.vel_mps = (Vec3){ ROLL_MPS, 0, -ROLL_SLOPE * ROLL_MPS };
            stone.spin_rad_s = (Vec3){ 0, ROLL_MPS / STONE_RADIUS_M, 0 };
        }
        bodies_add(b, &stone);
    }
    if (state == STATE_ASLEEP) { /* let them all settle and sleep before the timed steps */
        SurfaceQuery soil = surface_uniform(&SURFACE_HARD_SOIL);
        Terrain *level = calloc(1, sizeof *level);
        for (int32_t step = 0; level && step < 2 * BENCH_HZ; step++) {
            bodies_step(b, level, &soil, BENCH_DT_S);
        }
        free(level);
    }
}

static BodySpawn thrown_at_the_hill(Rng *rng) {
    Vec3 from = { 54 + 20 * rng_unit(rng), 54 + 20 * rng_unit(rng), 3 + 4 * rng_unit(rng) };
    BodySpawn stone = body_spawn_sphere(from, STONE_RADIUS_M, STONE_MASS_KG);
    stone.vel_mps = (Vec3){ 16 * rng_unit(rng) - 8, 16 * rng_unit(rng) - 8, 6 * rng_unit(rng) };
    stone.spin_rad_s = (Vec3){ 60 * rng_unit(rng) - 30, 60 * rng_unit(rng) - 30, 0 };
    return stone;
}
