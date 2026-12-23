/* The body step by itself: 200 stones thrown at the scene's hill, timed from just after the
 * throw until long after most lie, roll or slide on the ground; then the cost per body with one,
 * a thousand and a hundred thousand of them. */
#include "bench.h"

#include <stdio.h>

#include "bodies.h"
#include "clock.h"
#include "physics_constants.h"
#include "rng.h"

#define POSTS 128
#define THROWN_BODIES 200
#define THROWN_BUDGET_US 25.0
#define STONE_RADIUS_M 0.03f
#define STONE_MASS_KG 0.3f
#define FLIGHT_HEIGHT_M 2000.0f /* eleven seconds of fall with drag never reach the ground */
#define ROLL_SLOPE 0.05f        /* downhill to the east, with rolling resistance to match: */
#define ROLL_MPS 1.0f           /* the stones keep this speed for as long as the bench runs */
#define SINGLE_BATCH_STEPS 1000 /* one step of one body is shorter than reading the clock */
#define REFILL_STEPS 1000       /* 16 s: before any stone rolls off the slope or lands */

typedef enum { STATE_FLYING, STATE_ROLLING, STATE_FLYING_AND_ROLLING, STATE_ASLEEP } PoolState;

typedef struct {
    PoolState state;
    int32_t bodies, steps_per_frame;
} PoolLine;

static const SurfaceProps ROLL_FOREVER = { .friction = 1,
                                           .restitution = 0,
                                           .rolling_resistance = ROLL_SLOPE };

static void time_pool(Bench *bench, PoolLine line);
static void fill_pool(Bodies *b, PoolState state);
static BodySpawn thrown_at_the_hill(Rng *rng);
static void note_ns_per_body(Bench *bench, PoolLine line);

BENCH(bodies_step, "bodies_step (200 thrown at the hill, 11 s)", BENCH_PART, THROWN_BUDGET_US) {
    Terrain hill = { 0 };
    Bodies bodies = { 0 };
    if (terrain_init(&hill, POSTS, POSTS) &&
        bodies_init(&bodies, &(BodiesConfig){ .capacity = THROWN_BODIES,
                                              .air_density_kgm3 = AIR_DENSITY_KGM3 })) {
        terrain_add_hill(&hill, (Vec2){ 64, 64 }, 2.5f, 9);
        SurfaceQuery soil = surface_uniform(&SURFACE_HARD_SOIL);
        Rng rng;
        rng_seed(&rng, 1);
        for (int32_t i = 0; i < THROWN_BODIES; i++) {
            BodySpawn stone = thrown_at_the_hill(&rng);
            bodies_add(&bodies, &stone);
        }
        while (bench_next_frame(bench)) {
            bench_begin(bench);
            bodies_step(&bodies, &(BodySurroundings){ &hill, &soil, NULL }, SIM_DT_S);
            bench_end(bench);
        }
        char note[BENCH_NOTE_CHARS];
        snprintf(note, sizeof note, "%d awake at the end", bodies.awake_count);
        bench_note(bench, note);
    }
    bodies_shutdown(&bodies);
    terrain_shutdown(&hill);
}

BENCH(bodies_1_flying, "1000 x bodies_step (1 flying)", BENCH_OFF_FRAME, BENCH_NO_BUDGET) {
    time_pool(bench, (PoolLine){ STATE_FLYING, 1, SINGLE_BATCH_STEPS });
}

BENCH(bodies_1_rolling, "1000 x bodies_step (1 rolling)", BENCH_OFF_FRAME, BENCH_NO_BUDGET) {
    time_pool(bench, (PoolLine){ STATE_ROLLING, 1, SINGLE_BATCH_STEPS });
}

BENCH(bodies_1000_flying, "bodies_step (1000 flying)", BENCH_OFF_FRAME, BENCH_NO_BUDGET) {
    time_pool(bench, (PoolLine){ STATE_FLYING, 1000, 1 });
}

BENCH(bodies_1000_rolling, "bodies_step (1000 rolling)", BENCH_OFF_FRAME, BENCH_NO_BUDGET) {
    time_pool(bench, (PoolLine){ STATE_ROLLING, 1000, 1 });
}

BENCH(bodies_100000, "bodies_step (100000, half fly half roll)", BENCH_OFF_FRAME, BENCH_NO_BUDGET) {
    time_pool(bench, (PoolLine){ STATE_FLYING_AND_ROLLING, 100000, 1 });
}

BENCH(bodies_100000_asleep, "bodies_step (100000 asleep)", BENCH_OFF_FRAME, BENCH_NO_BUDGET) {
    time_pool(bench, (PoolLine){ STATE_ASLEEP, 100000, 1 });
}

static void time_pool(Bench *bench, PoolLine line) {
    Terrain slope = { 0 };
    Bodies pool = { 0 };
    if (terrain_init(&slope, POSTS, POSTS) &&
        bodies_init(&pool, &(BodiesConfig){ .capacity = line.bodies,
                                            .air_density_kgm3 = AIR_DENSITY_KGM3 })) {
        bool level = line.state == STATE_ASLEEP; /* they fall asleep during the warm-up */
        for (int32_t i = 0; !level && i < POSTS * POSTS; i++) {
            slope.height[i] = -ROLL_SLOPE * (float)(i % POSTS);
        }
        SurfaceQuery surface = surface_uniform(&ROLL_FOREVER);
        for (int32_t steps = 0; bench_next_frame(bench); steps += line.steps_per_frame) {
            if (steps % REFILL_STEPS == 0) {
                fill_pool(&pool, line.state);
            }
            bench_begin(bench);
            for (int32_t i = 0; i < line.steps_per_frame; i++) {
                bodies_step(&pool, &(BodySurroundings){ &slope, &surface, NULL }, SIM_DT_S);
            }
            bench_end(bench);
        }
        note_ns_per_body(bench, line);
    }
    bodies_shutdown(&pool);
    terrain_shutdown(&slope);
}

/* spread over the terrain: flying high in air, rolling east at a steady speed, or at rest */
static void fill_pool(Bodies *b, PoolState state) {
    while (b->awake_count > 0) {
        bodies_remove(b, b->awake[b->awake_count - 1]);
    }
    Rng rng;
    rng_seed(&rng, 1);
    for (int32_t i = 0; i < b->capacity; i++) {
        float x = 8 + 60 * rng_unit(&rng), y = 8 + 110 * rng_unit(&rng);
        float ground = state == STATE_ASLEEP ? 0 : -ROLL_SLOPE * x;
        BodySpawn stone = body_spawn_sphere((Vec3){ x, y, ground + STONE_RADIUS_M }, STONE_RADIUS_M,
                                            STONE_MASS_KG);
        bool flies = state == STATE_FLYING || (state == STATE_FLYING_AND_ROLLING && i % 2);
        if (flies) {
            stone.pos.z += FLIGHT_HEIGHT_M;
            stone.vel_mps = (Vec3){ 20 * rng_unit(&rng) - 10, 20 * rng_unit(&rng) - 10, 0 };
        } else if (state != STATE_ASLEEP) {
            stone.vel_mps = (Vec3){ ROLL_MPS, 0, -ROLL_SLOPE * ROLL_MPS };
            stone.spin_rad_s = (Vec3){ 0, ROLL_MPS / STONE_RADIUS_M, 0 };
        }
        bodies_add(b, &stone);
    }
}

static BodySpawn thrown_at_the_hill(Rng *rng) {
    Vec3 from = { 54 + 20 * rng_unit(rng), 54 + 20 * rng_unit(rng), 3 + 4 * rng_unit(rng) };
    BodySpawn stone = body_spawn_sphere(from, STONE_RADIUS_M, STONE_MASS_KG);
    stone.vel_mps = (Vec3){ 16 * rng_unit(rng) - 8, 16 * rng_unit(rng) - 8, 6 * rng_unit(rng) };
    stone.spin_rad_s = (Vec3){ 60 * rng_unit(rng) - 30, 60 * rng_unit(rng) - 30, 0 };
    return stone;
}

static void note_ns_per_body(Bench *bench, PoolLine line) {
    double body_steps = (double)bench->samples * line.bodies * line.steps_per_frame;
    char note[BENCH_NOTE_CHARS];
    snprintf(note, sizeof note, "%.1f ns a body", bench->sum_us * 1000 / body_steps);
    bench_note(bench, note);
}
