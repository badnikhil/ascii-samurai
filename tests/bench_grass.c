/* Grass on the 128 m world: the whole active rect sown with a meadow in a wind of 8 m/s, the wide
 * view at 1920x1080. */
#include "bench.h"

#include <stdlib.h>

#include "grass_bodies.h"
#include "grass_draw.h"
#include "grass_fixture.h"
#include "grass_sow.h"
#include "grass_wind.h"
#include "sim.h"
#include "view.h"

#define SEED 7
#define SCREEN_COLS 320 /* 1920x1080 in 6x12 cells */
#define SCREEN_ROWS 90
#define WINDY_STEPS 300 /* the meadow is drawn as the wind has bent it: longer lines, more ink */
#define DEFAULT_CPM 16.0f
#define STEP_BUDGET_US 80.0
#define WIND_BUDGET_US 120.0
#define BODIES 30
#define BODIES_BUDGET_US 45.0
#define TOPDOWN_BUDGET_US 1200.0
#define WIDE_BUDGET_US 1500.0
#define WIDEST_BUDGET_US 1550.0
#define SIDE_BUDGET_US 400.0
#define LYING_BUDGET_US 1600.0
#define ROLLING_BUDGET_US 2300.0
#define FALL_STEPS 120 /* until stones that are let go lie still */
#define APART_M 0.8f

static const Vec2 HELD = { 0, 0 }; /* the mean is held, what the weather asks for has no say */
static const Vec2 FOCUS = { 64.0f, 64.0f }; /* the hill top; the active rect is inside the ground */
static const Vec2 WIND_MPS = { 7.4f, 3.0f }; /* 8 m/s */
static const Vec2 TALL_GRASS = { 42, 71 };
static const Vec2 PLUCKED = { 0.5f, 0.2f };

typedef struct {
    Sim sim; /* for its terrain, clock, grid and grass */
    ViewOut out;
} Meadow;

static bool meadow_init(Meadow *meadow);
static void meadow_free(Meadow *meadow);
static void time_draw(Bench *bench, ViewKind view, float cells_per_metre);
static void time_draw_of(Bench *bench, Meadow *meadow, ViewKind view, float cells_per_metre);
static void lay_stones(Sim *sim);
static void roll_bodies(Sim *sim);
static void place_bodies(const Terrain *terrain, Vec2 middle, BodyProxy bodies[BODIES],
                         int32_t frame);

/* plucked again before it comes to rest, though a tuft at rest costs the same */
BENCH(grass_step, "grass_step (49k tufts swaying)", BENCH_PART, STEP_BUDGET_US) {
    Meadow meadow;
    if (meadow_init(&meadow)) {
        while (bench_next_frame(bench)) {
            if (bench->frame % 60 == 0) {
                grass_pluck(&meadow.sim.grass, PLUCKED);
            }
            bench_begin(bench);
            grass_step(&meadow.sim.grass, SIM_DT_S);
            bench_end(bench);
        }
    }
    meadow_free(&meadow);
}

/* a strong breeze with its gusts; the wind itself has a line of its own (bench_wind.c) */
BENCH(grass_step_wind, "grass_step_wind (49k tufts, gusty 8 m/s)", BENCH_PART, WIND_BUDGET_US) {
    Meadow meadow;
    if (meadow_init(&meadow)) {
        Sim *sim = &meadow.sim;
        while (bench_next_frame(bench)) {
            wind_step(&sim->wind, FOCUS, HELD, SIM_DT_S);
            bench_begin(bench);
            grass_step_wind(&sim->grass, &sim->wind);
            bench_end(bench);
            grass_step(&sim->grass, SIM_DT_S);
        }
    }
    meadow_free(&meadow);
}

/* one that walks and stones that roll, all within a few metres of each other in tall grass */
BENCH(grass_step_bodies, "grass_step_bodies (30 bodies)", BENCH_PART, BODIES_BUDGET_US) {
    Meadow meadow;
    if (meadow_init(&meadow)) {
        Sim *sim = &meadow.sim;
        BodyProxy bodies[BODIES];
        const GrassTouch touch = { .terrain = &sim->terrain,
                                   .bodies = bodies,
                                   .body_count = BODIES };
        while (bench_next_frame(bench)) {
            place_bodies(&sim->terrain, TALL_GRASS, bodies, bench->frame);
            grass_step_wind(&sim->grass, &sim->wind);
            grass_step(&sim->grass, SIM_DT_S);
            bench_begin(bench);
            grass_step_trail(&sim->grass, &sim->clock);
            grass_step_bodies(&sim->grass, &touch, SIM_DT_S);
            bench_end(bench);
        }
    }
    meadow_free(&meadow);
}

/* the worst step: the active rect has moved by a tile, which happens every 4 m of a walk */
BENCH(grass_step_moving, "grass_step (active rect moves)", BENCH_OFF_FRAME, BENCH_NO_BUDGET) {
    Meadow meadow;
    if (meadow_init(&meadow)) {
        while (bench_next_frame(bench)) {
            const Vec2 focus = { FOCUS.x + (float)(bench->frame % 2) * GROUND_TILE_M, FOCUS.y };
            ground_step(&meadow.sim.ground, focus, &meadow.sim.clock);
            bench_begin(bench);
            grass_step(&meadow.sim.grass, SIM_DT_S);
            bench_end(bench);
        }
    }
    meadow_free(&meadow);
}

/* what the grass adds to a picture: its shade and its blades */
BENCH(grass_topdown, "grass from above (16 per m)", BENCH_PART, TOPDOWN_BUDGET_US) {
    time_draw(bench, VIEW_TOPDOWN, DEFAULT_CPM);
}

BENCH(grass_topdown_wide, "grass from above (8 per m)", BENCH_OFF_FRAME, WIDE_BUDGET_US) {
    time_draw(bench, VIEW_TOPDOWN, DEFAULT_CPM / 2);
}

BENCH(grass_topdown_widest, "grass from above (4 per m)", BENCH_OFF_FRAME, WIDEST_BUDGET_US) {
    time_draw(bench, VIEW_TOPDOWN, DEFAULT_CPM / 4);
}

BENCH(grass_side, "grass from the side (16 per m)", BENCH_PART, SIDE_BUDGET_US) {
    time_draw(bench, VIEW_SIDE, DEFAULT_CPM);
}

/* stones stay where they fall, so what they cost adds up while he plays */
BENCH(grass_stones_lying, "grass from above (30 stones lie in it)", BENCH_PART, LYING_BUDGET_US) {
    Meadow meadow;
    if (meadow_init(&meadow)) {
        lay_stones(&meadow.sim);
        time_draw_of(bench, &meadow, VIEW_TOPDOWN, DEFAULT_CPM);
    }
    meadow_free(&meadow);
}

BENCH(grass_stones_rolling, "grass from above (30 bodies move)", BENCH_OFF_FRAME,
      ROLLING_BUDGET_US) {
    Meadow meadow;
    if (meadow_init(&meadow)) {
        roll_bodies(&meadow.sim);
        time_draw_of(bench, &meadow, VIEW_TOPDOWN, DEFAULT_CPM);
    }
    meadow_free(&meadow);
}

BENCH(grass_sow, "grass_sow (128 x 128 m)", BENCH_OFF_FRAME, BENCH_NO_BUDGET) {
    Meadow meadow;
    if (meadow_init(&meadow)) {
        while (bench_next_frame(bench)) {
            bench_begin(bench);
            grass_sow(&meadow.sim.grass, sim_land(&meadow.sim));
            bench_end(bench);
        }
    }
    meadow_free(&meadow);
}

BENCH(grass_hash, "grass_hash (active rect)", BENCH_OFF_FRAME, BENCH_NO_BUDGET) {
    Meadow meadow;
    if (meadow_init(&meadow)) {
        while (bench_next_frame(bench)) {
            bench_begin(bench);
            const uint32_t hash = grass_hash(&meadow.sim.grass);
            bench_keep(&hash);
            bench_end(bench);
        }
    }
    meadow_free(&meadow);
}

static bool meadow_init(Meadow *meadow) {
    *meadow = (Meadow){ 0 };
    if (!sim_init(&meadow->sim, &(SimConfig){ .seed = SEED }) ||
        !view_out_init(&meadow->out, SCREEN_COLS, SCREEN_ROWS)) {
        return false;
    }
    terrain_add_hill(&meadow->sim.terrain, FOCUS, 2.5f, 9.0f);
    grass_sow(&meadow->sim.grass, sim_land(&meadow->sim));
    wind_set_mean(&meadow->sim.wind, WIND_MPS);
    for (int32_t i = 0; i < WINDY_STEPS; i++) {
        sim_step(&meadow->sim, &(Input){ 0 });
    }
    return true;
}

static void meadow_free(Meadow *meadow) {
    view_out_free(&meadow->out);
    sim_shutdown(&meadow->sim);
}

static void time_draw(Bench *bench, ViewKind view, float cells_per_metre) {
    Meadow meadow;
    if (meadow_init(&meadow)) {
        time_draw_of(bench, &meadow, view, cells_per_metre);
    }
    meadow_free(&meadow);
}

/* Before every frame the picture is drawn anew without grass: the blades must meet the ground, not
 * the blades of the frame before, which would hide every one of them. */
static void time_draw_of(Bench *bench, Meadow *meadow, ViewKind view, float cells_per_metre) {
    Grass *grass = &meadow->sim.grass;
    const Terrain *terrain = &meadow->sim.terrain;
    const Vec3 look_at = { FOCUS.x, FOCUS.y, terrain_height(terrain, FOCUS.x, FOCUS.y) };
    const Camera camera = { look_at, look_at, cells_per_metre };
    const ViewScene scene = { &meadow->sim, &camera, 1.0f, look_at, 0 };
    const ViewFrame frame = view_frame_make(view, &scene, &meadow->out.world);
    while (bench_next_frame(bench)) {
        grass->is_sown = false;
        view_draw(view, &scene, &meadow->out);
        grass->is_sown = true;
        bench_begin(bench);
        if (view == VIEW_TOPDOWN) {
            grass_shade_ground(grass, &frame, &meadow->out.world);
            grass_draw_topdown(grass, terrain, &frame, &meadow->out);
        } else {
            grass_draw_side(grass, terrain, &frame, &meadow->out);
        }
        bench_end(bench);
    }
}

/* six rows of five round the middle of the picture */
static void lay_stones(Sim *sim) {
    for (int32_t i = 0; i < BODIES; i++) {
        const Vec2 at = { FOCUS.x + APART_M * ((float)(i % 5) - 2),
                          FOCUS.y + APART_M * ((float)(i / 5) - 2.5f) };
        const Vec3 from = { at.x, at.y, terrain_height(&sim->terrain, at.x, at.y) + 0.1f };
        if (!stones_add(&sim->stones, &sim->bodies, from, (Vec3){ 0 })) {
            abort();
        }
    }
    for (int32_t i = 0; i < FALL_STEPS; i++) {
        sim_step(sim, &(Input){ 0 });
    }
}

/* the picture of one moment in which each is on its way round its circle */
static void roll_bodies(Sim *sim) {
    BodyProxy bodies[BODIES];
    const GrassTouch touch = { .terrain = &sim->terrain, .bodies = bodies, .body_count = BODIES };
    for (int32_t i = 0; i < FALL_STEPS; i++) {
        place_bodies(&sim->terrain, FOCUS, bodies, i);
        grass_step_bodies(&sim->grass, &touch, SIM_DT_S);
    }
}

/* each goes round a circle of its own at walking speed */
static void place_bodies(const Terrain *terrain, Vec2 middle, BodyProxy bodies[BODIES],
                         int32_t frame) {
    const float speed_mps = 1.35f;
    for (int32_t i = 0; i < BODIES; i++) {
        const float circle_m = 1.0f + 0.2f * (float)i;
        const float angle = (float)i + (float)frame * SIM_DT_S * speed_mps / circle_m;
        const Vec2 way = { cosf(angle), sinf(angle) };
        const Vec2 at = vec2_add(middle, vec2_scale(way, circle_m));
        bodies[i] = (BodyProxy){ .foot = { at.x, at.y, terrain_height(terrain, at.x, at.y) },
                                 .vel_mps = { -way.y * speed_mps, way.x * speed_mps, 0 },
                                 .radius_m = i == 0 ? 0.15f : 0.05f,
                                 .height_m = i == 0 ? 1.65f : 0.10f,
                                 .mass_kg = 1.4f };
    }
}
