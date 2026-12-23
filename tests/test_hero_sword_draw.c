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
static void swing(HeroSword *sword, float step_rad, float mps);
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
    sword->channel[SWORD_OUT] = 0.3f;
    CHECK_NEAR(blade_length(rods, hero_sword_rods(sword, 1, rods)), 0.3, 0.01);
    sword->move = MOVE_GUARD;
    CHECK_NEAR(blade_length(rods, hero_sword_rods(sword, 1, rods)), BLADE_M, 0.01);
}

/* 1.9 cm off the straight line in the middle, the edge outside */
TEST_F(Picture, blade_is_curved_with_its_edge_outside) {
    HeroSword *sword = &fixture->sim.sword;
    sword->move = MOVE_GUARD;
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
