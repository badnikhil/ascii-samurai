/* The step of the bodies among 2000 static colliders in a patch of 64 m x 48 m, about what a grove
 * around the hero holds, with 200 stones that meet each other; what the same step costs with no
 * collider, and with a heap; and the searches others will ask for. */
#include "bench.h"

#include <stdio.h>

#include "bodies.h"
#include "clock.h"
#include "physics_constants.h"
#include "rng.h"

#define POSTS 128
#define STONES 200
#define STATICS 2000
#define HEAP_STONES 32
#define BUDGET_US 60.0 /* 25 for the stones alone, 35 for what they meet */
#define REFILL_STEPS 240
#define QUERIES 1000

typedef struct {
    int32_t statics, stones;
    bool meet;
    float patch_x_m, patch_y_m; /* the stones start over a patch of this size */
} Crowd;

static void time_crowd(Bench *bench, Crowd crowd);
static void plant(Colliders *c, int32_t count);
static void throw_all(Bodies *b, const Crowd *crowd);

static const SurfaceProps WOOD = { 0.4f, 0.5f, 0.02f, 0 };

BENCH(crowd_statics, "bodies (200 awake, 2000 statics)", BENCH_PART, BUDGET_US) {
    time_crowd(bench, (Crowd){ STATICS, STONES, true, 60, 44 });
}

BENCH(crowd_no_statics, "bodies (200 awake, 0 statics)", BENCH_OFF_FRAME, BENCH_NO_BUDGET) {
    time_crowd(bench, (Crowd){ 0, STONES, true, 60, 44 });
}

BENCH(crowd_alone, "bodies (200 awake, 0 statics, not meeting)", BENCH_OFF_FRAME, BENCH_NO_BUDGET) {
    time_crowd(bench, (Crowd){ 0, STONES, false, 60, 44 });
}

BENCH(crowd_heap, "bodies (32 fall on one heap)", BENCH_OFF_FRAME, BENCH_NO_BUDGET) {
    time_crowd(bench, (Crowd){ 0, HEAP_STONES, true, 0.5f, 0.5f });
}

BENCH(crowd_big_heap, "bodies (200 fall on one heap)", BENCH_OFF_FRAME, BENCH_NO_BUDGET) {
    time_crowd(bench, (Crowd){ 0, STONES, true, 0.8f, 0.8f });
}

BENCH(collider_queries, "1000 x colliders_query_circle (3 m, 2000 statics)", BENCH_OFF_FRAME,
      BENCH_NO_BUDGET) {
    Colliders colliders;
    if (!colliders_init(&colliders, STATICS)) {
        return;
    }
    plant(&colliders, STATICS);
    while (bench_next_frame(bench)) {
        ColliderId found[64];
        int32_t in_all = 0;
        bench_begin(bench);
        for (int32_t i = 0; i < QUERIES; i++) {
            Vec2 at = { 32 + 0.06f * (float)i, 40 + 0.04f * (float)(i * 7 % 1000) };
            in_all += colliders_query_circle(&colliders, at, 3, found, 64);
        }
        bench_end(bench);
        bench_keep(&in_all);
    }
    colliders_shutdown(&colliders);
}

static void time_crowd(Bench *bench, Crowd crowd) {
    Terrain ground = { 0 };
    Colliders colliders = { 0 };
    Bodies bodies = { 0 };
    if (terrain_init(&ground, POSTS, POSTS) && colliders_init(&colliders, STATICS) &&
        bodies_init(&bodies, &(BodiesConfig){ crowd.stones, AIR_DENSITY_KGM3, crowd.meet })) {
        terrain_add_hill(&ground, (Vec2){ 64, 64 }, 2.5f, 9);
        plant(&colliders, crowd.statics);
        SurfaceQuery soil = surface_uniform(&SURFACE_HARD_SOIL);
        BodySurroundings around = { &ground, &soil, &colliders };
        int64_t awake = 0;
        int32_t step = 0;
        for (; bench_next_frame(bench); step++) {
            if (step % REFILL_STEPS == 0) {
                throw_all(&bodies, &crowd);
            }
            bench_begin(bench);
            bodies_step(&bodies, &around, SIM_DT_S);
            bench_end(bench);
            awake += bodies.awake_count;
        }
        char note[BENCH_NOTE_CHARS];
        snprintf(note, sizeof note, "%.0f awake", (double)awake / step);
        bench_note(bench, note);
    }
    bodies_shutdown(&bodies);
    colliders_shutdown(&colliders);
    terrain_shutdown(&ground);
}

/* stems of 5 to 30 cm */
static void plant(Colliders *c, int32_t count) {
    Rng rng;
    rng_seed(&rng, 2);
    for (int32_t i = 0; i < count; i++) {
        float x = 32 + 64 * rng_unit(&rng), y = 40 + 48 * rng_unit(&rng);
        Shape stem = shape_post((Vec3){ x, y, -1 }, 0.025f + 0.125f * rng_unit(&rng), 8);
        colliders_add(c, &stem, &WOOD);
    }
}

static void throw_all(Bodies *b, const Crowd *crowd) {
    while (b->count > 0) {
        bodies_remove(b, b->count - 1);
    }
    Rng rng;
    rng_seed(&rng, 1);
    for (int32_t i = 0; i < crowd->stones; i++) {
        float east_m = crowd->patch_x_m * (rng_unit(&rng) - 0.5f);
        float north_m = crowd->patch_y_m * (rng_unit(&rng) - 0.5f);
        Vec3 at = { 64 + east_m, 64 + north_m, 3 + 0.11f * (float)i * 10 / (float)crowd->stones };
        BodySpawn stone = body_spawn_sphere(at, 0.05f, 1.4f);
        if (crowd->patch_x_m > 1) {
            stone.vel_mps =
                (Vec3){ 16 * rng_unit(&rng) - 8, 16 * rng_unit(&rng) - 8, 6 * rng_unit(&rng) };
        }
        stone.restitution = 0.83f;
        stone.friction = 0.65f;
        bodies_add(b, &stone);
    }
}
