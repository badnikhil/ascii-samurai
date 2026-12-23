/* Her sword in the picture: the parts of it that show, and the arc behind a fast tip. */
#include "check.h"

#include "hero_draw.h"
#include "hero_sword_draw.h"
#include "sim.h"
#include "view.h"
#include "view_grounds.h"

#include <string.h>

#define SCREEN_COLS 120
#define SCREEN_ROWS 60
#define CPM 16.0f
#define ARC_RADIUS_M 1.0f
#define ARC_STEP_RAD 0.35f /* 21 m/s for a tip 1 m from the shoulder */

typedef struct {
    Sim sim;
    ViewOut out;
    ViewFrame hers;
    HeroSword sword;
} Picture;

static bool picture_setup(Picture *fixture);
static void picture_teardown(Picture *fixture);
static void pull_out(HeroSword *sword, float out_m);
static void press_and_wait(Sim *sim, Action key, int32_t steps);
static void swing(HeroSword *sword, float step_rad, float mps);
static int64_t light_in(const Grid *grid);
static Vec3 on_arc(float angle_rad, float radius_m);
static float blade_length(const SwordRod *rods, int32_t count);
static int32_t ink_near(const Grid *grid, const ViewFrame *hers, Vec3 at);
static int32_t ink(const Grid *grid);

FIXTURE(Picture, picture_setup, picture_teardown)

static const Vec3 MIDDLE = { 60, 50, 1.3f };

TEST_F(Picture, only_as_much_of_the_blade_shows_as_is_out_of_the_sheath) {
    HeroSword *sword = &fixture->sim.sword;
    SwordRod rods[SWORD_RODS];
    CHECK_NEAR(blade_length(rods, hero_sword_rods(sword, 1, rods)), 0, 1e-6);
    pull_out(sword, 0.3f);
    CHECK_NEAR(blade_length(rods, hero_sword_rods(sword, 1, rods)), 0.3, 0.01);
    pull_out(sword, 1);
    CHECK_NEAR(blade_length(rods, hero_sword_rods(sword, 1, rods)), BLADE_M, 0.01);
    pull_out(sword, 0.3f); /* as far along the sheath, but beside it */
    sword->sweep.base.z += 0.2f;
    sword->sweep.prev_base = sword->sweep.base;
    CHECK_NEAR(blade_length(rods, hero_sword_rods(sword, 1, rods)), BLADE_M, 0.01);
    pull_out(sword, 0.3f); /* there, but it points up */
    sword->axes = body_axes_from((Vec3){ 0, 1, 0 }, (Vec3){ 1, 0, 0 });
    CHECK_NEAR(blade_length(rods, hero_sword_rods(sword, 1, rods)), BLADE_M, 0.01);
}

/* it goes in from the point on, little by little, and is whole until then */
TEST_F(Picture, steel_never_vanishes_on_its_way_into_the_sheath) {
    SwordRod rods[SWORD_RODS];
    press_and_wait(&fixture->sim, ACT_ATTACK, 2 * SIM_HZ);
    float before_m = blade_length(rods, hero_sword_rods(&fixture->sim.sword, 1, rods));
    CHECK_NEAR(before_m, BLADE_M, 0.01);
    float most_m = 0;
    for (int32_t i = 0; i < 2 * SIM_HZ; i++) {
        press_and_wait(&fixture->sim, i == 0 ? ACT_SHEATHE : ACT_COUNT, 1);
        const float now_m = blade_length(rods, hero_sword_rods(&fixture->sim.sword, 1, rods));
        most_m = fmaxf(most_m, fabsf(now_m - before_m));
        before_m = now_m;
    }
    CHECK(most_m < 0.05f);
    CHECK_NEAR(before_m, 0, 1e-6);
}

TEST_F(Picture, debug_layer_shows_where_the_edge_went_and_what_it_struck) {
    HeroSword *sword = &fixture->sim.sword;
    Grid *grid = &fixture->out.hero;
    sword_sweeps_draw(sword, &fixture->hers, grid);
    CHECK_INT(ink(grid), 0);
    press_and_wait(&fixture->sim, ACT_ATTACK, SIM_HZ / 2);
    sword_sweeps_draw(sword, &fixture->hers, grid);
    const int32_t swept = ink(grid);
    CHECK(swept > 100);
    sword->last_strike.at = (Vec3){ MIDDLE.x - 2, MIDDLE.y, 2 };
    sword->steps_since_strike = 0;
    sword_sweeps_draw(sword, &fixture->hers, grid);
    CHECK(ink(grid) > swept);
}

/* 1.9 cm off the straight line in the middle, the edge outside */
TEST_F(Picture, blade_is_curved_with_its_edge_outside) {
    HeroSword *sword = &fixture->sim.sword;
    pull_out(sword, 1);
    SwordRod rods[SWORD_RODS];
    const int32_t count = hero_sword_rods(sword, 1, rods);
    float off_m = 0;
    for (int32_t i = 0; i < count; i++) {
        if (rods[i].stuff == STUFF_BLADE) {
            const Vec3 way = vec3_sub(rods[i].b, sword->sweep.base);
            off_m = fmaxf(off_m, vec3_dot(way, sword->sweep.edge));
        }
    }
    CHECK_NEAR(off_m, 0.019, 0.001);
}

/* between two steps the tip has gone 35 cm, 16 characters: there it left light too */
TEST_F(Picture, fast_tip_leaves_an_arc_without_gaps) {
    Grid *grid = &fixture->out.hero;
    swing(&fixture->sword, ARC_STEP_RAD, 21);
    sword_trail_draw(&fixture->sword, &fixture->hers, grid);
    int32_t gaps = 0;
    for (int32_t i = 0; i < 20; i++) {
        const float angle = -(float)i / 20 * 3 * ARC_STEP_RAD;
        gaps += ink_near(grid, &fixture->hers, on_arc(angle, ARC_RADIUS_M)) == 0;
    }
    CHECK_INT(gaps, 0);
}

TEST_F(Picture, slow_blade_leaves_nothing) {
    swing(&fixture->sword, ARC_STEP_RAD / 3, 7);
    sword_trail_draw(&fixture->sword, &fixture->hers, &fixture->out.hero);
    CHECK_INT(ink(&fixture->out.hero), 0);
}

/* in her 2 x 4 pixel characters these are empty: they would only wipe out the grass behind */
TEST_F(Picture, arc_has_no_glyph_without_ink) {
    const Grid *grid = &fixture->out.hero;
    swing(&fixture->sword, ARC_STEP_RAD, 21);
    sword_trail_draw(&fixture->sword, &fixture->hers, &fixture->out.hero);
    int32_t empty = 0;
    for (int32_t i = 0; i < grid->cols * grid->rows; i++) {
        const bool taken = grid->depth_m[i] < DEPTH_FAR_M;
        empty += taken && strchr(" .'`,:;-", grid->cells[i].glyph + GLYPH_FIRST) != NULL;
    }
    CHECK(ink(grid) > 0);
    CHECK_INT(empty, 0);
}

/* 45 degrees from step to step: a straight line would pass 8 cm, 4 characters, inside the circle */
TEST_F(Picture, arc_is_round_between_two_steps) {
    swing(&fixture->sword, 0.8f, 48);
    sword_trail_draw(&fixture->sword, &fixture->hers, &fixture->out.hero);
    CHECK(ink_near(&fixture->out.hero, &fixture->hers, on_arc(-0.4f, ARC_RADIUS_M)) > 0);
}

TEST_F(Picture, arc_is_only_at_the_outer_end_of_the_blade) {
    swing(&fixture->sword, ARC_STEP_RAD, 21);
    sword_trail_draw(&fixture->sword, &fixture->hers, &fixture->out.hero);
    const Vec3 middle = on_arc(-ARC_STEP_RAD, ARC_RADIUS_M - 0.35f * BLADE_M);
    CHECK_INT(ink_near(&fixture->out.hero, &fixture->hers, middle), 0);
}

/* not in jumps from step to step: the picture comes more often than those */
TEST_F(Picture, arc_fades_between_the_steps_too) {
    int64_t light[3];
    for (int32_t i = 0; i < 3; i++) {
        grid_clear(&fixture->out.hero);
        swing(&fixture->sword, ARC_STEP_RAD, 21);
        fixture->sword.sweep.prev_base = fixture->sword.sweep.base; /* only the arc changes */
        fixture->hers.alpha = 0.5f * (float)i;
        sword_trail_draw(&fixture->sword, &fixture->hers, &fixture->out.hero);
        light[i] = light_in(&fixture->out.hero);
    }
    CHECK(light[0] > light[1] && light[1] > light[2]);
}

/* it goes as fast as in a cut there when she draws on the run: the sheath swings round */
TEST_F(Picture, blade_leaves_no_arc_in_its_sheath) {
    Sim *sim = &fixture->sim;
    Input in = { .move = { 1, 0 } };
    in.held[ACT_RUN] = true;
    float fastest_mps = 0, lights_mps = 0;
    for (int32_t i = 0; i < 2 * SIM_HZ && sim->sword.move != MOVE_DRAW_CUT; i++) {
        in.pressed[ACT_ATTACK] = i == SIM_HZ;
        sim_step(sim, &in);
        fastest_mps = fmaxf(fastest_mps, sim->sword.sweep.tip_mps);
        const HeroSword *sword = &sim->sword;
        const float arc_mps = sword->move == MOVE_DRAW ? sword->trail_mps[sword->trail_head] : 0;
        lights_mps = fmaxf(lights_mps, arc_mps);
    }
    CHECK(fastest_mps > 10); /* from there on a free blade leaves light */
    CHECK_NEAR(lights_mps, 0, 1e-6);
}

/* light is no body: things behind it still show, and it makes no holes in her */
TEST_F(Picture, arc_is_neither_solid_nor_a_hole_in_what_is) {
    Grid *grid = &fixture->out.hero;
    swing(&fixture->sword, ARC_STEP_RAD, 21);
    const Cell body = cell_glyph(GLYPH_PLATE, (Rgb){ 9, 9, 9 });
    for (int32_t i = 0; i < grid->cols * grid->rows; i += 2) {
        const CellPos at = { i % grid->cols, i / grid->cols };
        grid_put_flagged(grid, at, 1000, (FlaggedCell){ body, CELL_SOLID });
    }
    sword_trail_draw(&fixture->sword, &fixture->hers, grid);
    int32_t faint = 0, solid = 0, bright = 0;
    for (int32_t i = 0; i < grid->cols * grid->rows; i++) {
        const bool lit = grid->cells[i].glyph != GLYPH_NONE && grid->cells[i].b != 9;
        solid += i % 2 == 1 && (grid->flags[i] & CELL_SOLID);
        bright += i % 2 == 0 && lit;
        faint += i % 2 == 0 && lit && grid->cells[i].b < 0.9f * 255;
    }
    CHECK(bright > 0);
    CHECK_INT(faint, 0);
    CHECK_INT(solid, 0);
}

static bool picture_setup(Picture *fixture) {
    ground_level(&fixture->sim, 0);
    const Vec3 feet = { MIDDLE.x, MIDDLE.y, 0 };
    sim_set_hero(&fixture->sim, world_add_entity(&fixture->sim.world, feet, 0.22f, 1.65f));
    if (!view_out_init(&fixture->out, SCREEN_COLS, SCREEN_ROWS)) {
        return false;
    }
    const Camera camera = { feet, feet, CPM };
    const ViewScene scene = { .sim = &fixture->sim, .camera = &camera, .alpha = 1, .focus = feet };
    const ViewFrame frame = view_frame_make(VIEW_SIDE, &scene, &fixture->out.world);
    fixture->hers = view_hero_frame(&frame);
    grid_clear(&fixture->out.hero);
    return true;
}

static void picture_teardown(Picture *fixture) {
    view_out_free(&fixture->out);
    sim_shutdown(&fixture->sim);
}

/* the hilt so far from the mouth of the sheath, the blade still in line with it */
static void pull_out(HeroSword *sword, float out_m) {
    sword->sweep.base = vec3_sub(sword->sheath.mouth, vec3_scale(sword->sheath.to_tip, out_m));
    sword->sweep.prev_base = sword->sweep.base;
}

/* ACT_COUNT is no key */
static void press_and_wait(Sim *sim, Action key, int32_t steps) {
    Input in = { 0 };
    for (int32_t i = 0; i < steps; i++) {
        if (key < ACT_COUNT) {
            in.pressed[key] = i == 0;
        }
        sim_step(sim, &in);
    }
}

/* the blade has come down through an arc in the plane of the picture and is at angle 0 now */
static void swing(HeroSword *sword, float step_rad, float mps) {
    *sword = (HeroSword){ .move = MOVE_FALLING_CUT, .trail_head = SWORD_TRAIL_STEPS - 1 };
    for (int32_t i = 0; i < SWORD_TRAIL_STEPS; i++) {
        const float angle = (float)(i + 1 - SWORD_TRAIL_STEPS) * step_rad;
        sword->trail[i][0] = on_arc(angle, ARC_RADIUS_M - BLADE_M);
        sword->trail[i][1] = on_arc(angle, ARC_RADIUS_M);
        sword->trail_mps[i] = mps;
    }
    sword->sweep.base = on_arc(0, ARC_RADIUS_M - BLADE_M);
    sword->sweep.prev_base = on_arc(-step_rad, ARC_RADIUS_M - BLADE_M);
    sword->axes = body_axes_from((Vec3){ 0, 1, 0 }, (Vec3){ 0, 0, 1 });
    sword->prev_axes = sword->axes;
}

static Vec3 on_arc(float angle_rad, float radius_m) {
    return vec3_add(MIDDLE, (Vec3){ cosf(angle_rad) * radius_m, 0, -sinf(angle_rad) * radius_m });
}

static float blade_length(const SwordRod *rods, int32_t count) {
    float length_m = 0;
    for (int32_t i = 0; i < count; i++) {
        length_m += rods[i].stuff == STUFF_BLADE ? vec3_len(vec3_sub(rods[i].b, rods[i].a)) : 0;
    }
    return length_m;
}

static int32_t ink_near(const Grid *grid, const ViewFrame *hers, Vec3 at) {
    const ScreenPos pos = view_project(hers, at);
    const int32_t col = floor_to_i32(pos.col * HERO_SCALE),
                  row = floor_to_i32(pos.row * HERO_SCALE);
    int32_t found = 0;
    for (int32_t r = row - 1; r <= row + 1; r++) {
        for (int32_t c = col - 1; c <= col + 1; c++) {
            const CellPos cell = { c, r };
            found += grid_contains(grid, cell) && grid->cells[c + r * grid->cols].glyph;
        }
    }
    return found;
}

static int32_t ink(const Grid *grid) {
    int32_t found = 0;
    for (int32_t i = 0; i < grid->cols * grid->rows; i++) {
        found += grid->cells[i].glyph != GLYPH_NONE;
    }
    return found;
}

static int64_t light_in(const Grid *grid) {
    int64_t light = 0;
    for (int32_t i = 0; i < grid->cols * grid->rows; i++) {
        light += grid->cells[i].glyph != GLYPH_NONE ? grid->cells[i].b : 0;
    }
    return light;
}
