/* What a cut costs: asking stems one by one, the sword's step among things it can hit, and the
 * debug layer that shows the sweeps. */
#include "bench.h"

#include "hero_sword_draw.h"
#include "rng.h"
#include "scene.h"
#include "settings.h"

#define STEMS 10000
#define STEMS_BUDGET_US 100
#define SWORD_BUDGET_US 5
#define LAYER_BUDGET_US 500 /* not in play */
#define CUT_EVERY_STEPS 40
#define THINGS 8

static void time_layer(Bench *bench, ViewKind view);

/* stems 10 cm apart under a sweep of 8 degrees: one in eight or so is hit */
BENCH(cut_stems, "cut_sweep_hit_segment x10k", BENCH_OFF_FRAME, STEMS_BUDGET_US) {
    static Vec3 foot[STEMS], top[STEMS];
    const CutSweep sweep = { .from = { { 0, 0, 0.4f }, { 0.71f, 0, 0.3f } },
                             .to = { { 0.03f, 0.02f, 0.4f }, { 0.7f, 0.12f, 0.3f } },
                             .min = { 0, 0, 0.3f },
                             .max = { 0.71f, 0.12f, 0.4f } };
    Rng rng;
    rng_seed(&rng, 1);
    for (int32_t i = 0; i < STEMS; i++) {
        foot[i] = (Vec3){ rng_range(&rng, 0, 0.75f), rng_range(&rng, 0, 0.25f), 0 };
        top[i] = vec3_add(foot[i], (Vec3){ 0.02f, 0.01f, rng_range(&rng, 0.2f, 0.9f) });
    }
    while (bench_next_frame(bench)) {
        float sum = 0;
        bench_begin(bench);
        for (int32_t i = 0; i < STEMS; i++) {
            const CutHit hit = cut_sweep_hit_segment(&sweep, foot[i], top[i]);
            sum += hit.is_hit ? hit.height_m : 0;
        }
        bench_keep(&sum);
        bench_end(bench);
    }
}

/* posts all round her and as many stones in the air: every cut meets something */
BENCH(sword_among_things, "hero_sword among posts and stones", BENCH_PART, SWORD_BUDGET_US) {
    Terrain ground;
    Colliders colliders;
    Bodies bodies;
    if (!terrain_init(&ground, 128, 128) || !colliders_init(&colliders, THINGS) ||
        !bodies_init(&bodies, &(BodiesConfig){ .capacity = THINGS })) {
        return; /* timed nothing: the run fails */
    }
    HeroGait gait;
    HeroSword sword;
    const HeroMotion motion = { .pos = { 50, 50, 0 }, .grounded = true };
    const SwordSurroundings around = { &ground, &colliders, &bodies, 0 };
    for (int32_t i = 0; i < THINGS; i++) {
        const float round = TAU_F * ((float)i + 0.5f) / THINGS;
        const Vec3 at = { 50 + cosf(round), 50 + sinf(round), 0 };
        const Shape post = shape_post(at, 0.08f, 2);
        colliders_add(&colliders, &post, i % 2 ? &SURFACE_WOOD : &SURFACE_STONE);
        const Vec3 stone = { 50 + 0.9f * sinf(round), 50 + 0.9f * cosf(round), 1.2f };
        bodies_add(&bodies, &(BodySpawn){ .pos = stone, .radius_m = 0.05f, .mass_kg = 1.4f });
    }
    hero_gait_stand(&gait, &motion, &(EntitySurroundings){ &ground, NULL });
    hero_sword_put_on(&sword, &gait.body);
    for (int32_t i = 0; bench_next_frame(bench); i++) {
        Input in = { 0 };
        in.pressed[ACT_ATTACK] = i % CUT_EVERY_STEPS == 0;
        hero_gait_step(&gait, &motion, &(EntitySurroundings){ &ground, NULL }, SIM_DT_S);
        bench_begin(bench);
        hero_sword_step(&sword, &in, false, SIM_DT_S);
        gait.stance = hero_sword_stance(&sword);
        hero_sword_hold(&sword, &gait.body, &around, SIM_DT_S);
        bench_end(bench);
    }
    bodies_shutdown(&bodies);
    colliders_shutdown(&colliders);
    terrain_shutdown(&ground);
}

BENCH(sweeps_topdown, "debug layer sweeps, topdown", BENCH_OFF_FRAME, LAYER_BUDGET_US) {
    time_layer(bench, VIEW_TOPDOWN);
}

BENCH(sweeps_side, "debug layer sweeps, side", BENCH_OFF_FRAME, LAYER_BUDGET_US) {
    time_layer(bench, VIEW_SIDE);
}

static void time_layer(Bench *bench, ViewKind view) {
    Settings settings;
    Scene scene;
    ViewOut out;
    settings_defaults(&settings);
    SceneConfig config = { scene_find("flat"), { .seed = settings.seed }, view, 16 };
    if (!scene_init(&scene, &config)) {
        return; /* timed nothing: the run fails */
    }
    if (view_out_init(&out, settings.fb_w / settings.cell_w, settings.fb_h / settings.cell_h)) {
        Input in = { 0 };
        for (int32_t i = 0; bench_next_frame(bench); i++) {
            in.pressed[ACT_ATTACK] = i % CUT_EVERY_STEPS == 0;
            scene_step(&scene, &in);
            const Vec3 feet = scene.sim.world.ents[scene.marker].pos;
            const Camera camera = { feet, feet, 16 };
            const ViewScene shown = {
                .sim = &scene.sim, .camera = &camera, .alpha = 1, .focus = feet
            };
            const ViewFrame frame = view_frame_make(view, &shown, &out.world);
            grid_clear(&out.fine);
            bench_begin(bench);
            sword_sweeps_draw(&scene.sim.sword, &frame, &out.fine);
            bench_end(bench);
        }
        view_out_free(&out);
    }
    scene_shutdown(&scene);
}
