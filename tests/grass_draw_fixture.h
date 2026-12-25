/* grass_draw_fixture: what the tests of grass_draw share: test_grass_draw.c,
 * test_grass_draw_side.c. */
#ifndef GRASS_DRAW_FIXTURE_H
#define GRASS_DRAW_FIXTURE_H
#include <math.h>

#include "check.h"

#include "grass_blade.h"
#include "grass_draw.h"
#include "grass_fixture.h"
#include "sim.h"
#include "view.h"

#define POSTS 32 /* 32 x 32 m */
#define SCREEN_COLS 160
#define SCREEN_ROWS 60
#define CPM 16.0f
#define ONE_BLADE_COVER 86 /* of 255: a third of the 3 blades drawn at 16 cells per metre */
#define FULL_COVER 255

static const GroundCell TUFT = { 66, 61 }; /* 16.6 m, 15.4 m */

static const Vec2 HILL_M = { 17.5f, 16.0f };

static const Vec3 LOOK_AT = { 16.3f, 15.2f, 0 };

static const Vec3 FLAT_M = { 10.0f, 6.0f, 0 }; /* the hill is 12 m away */

#define FLAT_ROW 24 /* of ground cells, at 6.1 m */

typedef struct {
    Sim sim; /* bare ground with a hill of 1.5 m close to the tuft */
    ViewOut out;
} Stage;

typedef struct {
    int32_t col, row;
} FinePos;

static inline bool stage_setup(Stage *fixture);
static inline void stage_teardown(Stage *fixture);
static inline void plant(Stage *stage, GroundCell cell, uint8_t cover, uint8_t length_cm);
static inline void plant_row(Stage *stage, int32_t iy, uint8_t length_cm);
static inline void plant_everywhere(Stage *stage, uint8_t length_cm);
static inline ViewFrame look(Stage *stage, ViewKind view, Vec3 look_at, float cpm);
static inline void draw(Stage *stage, ViewKind view, Vec3 look_at, float cpm);
static inline void draw_picture(const Sim *sim, ViewKind view, Vec3 focus, float cpm, ViewOut *out);
static inline Vec3 foot_of(const Stage *stage, const GrassBlade *blade);
static inline FinePos fine_cell(const ViewFrame *frame, Vec3 p);
static inline void check_blade_from_foot_to_tip(Stage *stage, ViewKind view, Vec2 sway);
static inline int32_t inked_in_row(const Grid *fine, int32_t row);
static inline int32_t inked_in_col(const Grid *fine, int32_t col);
static inline int32_t count_glyph(const Grid *grid, uint8_t glyph);
static inline int32_t ink_count(const Grid *grid);

static inline bool stage_setup(Stage *fixture) {
    if (!sim_init_with_terrain(&fixture->sim, &(SimConfig){ .seed = 5 }, POSTS, POSTS) ||
        !view_out_init(&fixture->out, SCREEN_COLS, SCREEN_ROWS)) {
        return false;
    }
    const Input idle = { 0 };
    terrain_add_hill(&fixture->sim.terrain, HILL_M, 1.5f, 2.0f);
    fixture->sim.grass.is_sown = true; /* by plant */
    sim_step(&fixture->sim, &idle);
    return true;
}

static inline void stage_teardown(Stage *fixture) {
    view_out_free(&fixture->out);
    sim_shutdown(&fixture->sim);
}

static inline void plant(Stage *stage, GroundCell cell, uint8_t cover, uint8_t length_cm) {
    const Grass *grass = &stage->sim.grass;
    const int32_t i = ground_index(grass->grid, cell.ix, cell.iy);
    grass->species[i] = GRASS_IMPERATA;
    grass->cover[i] = cover;
    grass->length_cm[i] = grass->max_length_cm[i] = length_cm;
}

static inline void plant_row(Stage *stage, int32_t iy, uint8_t length_cm) {
    const GroundRect all = ground_bounds(&stage->sim.ground);
    for (int32_t ix = all.ix0; ix < all.ix1; ix++) {
        plant(stage, (GroundCell){ ix, iy }, FULL_COVER, length_cm);
    }
}

static inline void plant_everywhere(Stage *stage, uint8_t length_cm) {
    const GroundRect all = ground_bounds(&stage->sim.ground);
    for (int32_t iy = all.iy0; iy < all.iy1; iy++) {
        plant_row(stage, iy, length_cm);
    }
}

/* the frame of a camera at look_at, over cleared grids */
static inline ViewFrame look(Stage *stage, ViewKind view, Vec3 look_at, float cpm) {
    const Camera camera = { look_at, look_at, cpm };
    const ViewScene scene = { &stage->sim, &camera, 1.0f, look_at, 0 };
    grid_clear(&stage->out.world);
    grid_clear(&stage->out.fine);
    return view_frame_make(view, &scene, &stage->out.world);
}

static inline void draw(Stage *stage, ViewKind view, Vec3 look_at, float cpm) {
    const ViewFrame frame = look(stage, view, look_at, cpm);
    if (view == VIEW_TOPDOWN) {
        grass_shade_ground(&stage->sim.grass, &frame, &stage->out.world);
        grass_draw_topdown(&stage->sim.grass, &stage->sim.terrain, &frame, &stage->out);
    } else {
        grass_draw_side(&stage->sim.grass, &stage->sim.terrain, &frame, &stage->out);
    }
}

/* the whole picture, with her at the middle of it */
static inline void draw_picture(const Sim *sim, ViewKind view, Vec3 focus, float cpm,
                                ViewOut *out) {
    const Camera camera = { focus, focus, cpm };
    const ViewScene scene = { sim, &camera, 1.0f, focus, 0 };
    view_draw(view, &scene, out);
}

static inline Vec3 foot_of(const Stage *stage, const GrassBlade *blade) {
    const Vec2 at = blade->foot_m;
    return (Vec3){ at.x, at.y, terrain_height(&stage->sim.terrain, at.x, at.y) };
}

static inline FinePos fine_cell(const ViewFrame *frame, Vec3 p) {
    const ScreenPos s = view_project(frame, p);
    return (FinePos){ floor_to_i32(s.col * FINE_SCALE), floor_to_i32(s.row * FINE_SCALE) };
}

/* One tuft on the flank of the hill that shows one blade, which leans by `sway` more than by its
 * own droop. Its tip is worked out here with sines. */
static inline void check_blade_from_foot_to_tip(Stage *stage, ViewKind view, Vec2 sway) {
    /* the hero stands just in front of the blade: then the side view thins nothing out */
    const Vec3 look_at = { LOOK_AT.x, (float)TUFT.iy * GROUND_CELL_M, 0 };
    plant(stage, TUFT, ONE_BLADE_COVER, 90);
    grass_pluck(&stage->sim.grass, sway);
    const ViewFrame frame = look(stage, view, look_at, CPM);
    draw(stage, view, look_at, CPM);
    const GrassBlade blade = grass_blade(stage->sim.grass.seed, TUFT, 0, grass_shoots(0.9f, 0.9f));
    const Vec3 foot = foot_of(stage, &blade);
    const Vec2 lean = vec2_add(blade.rest_lean_rad, sway);
    const float rad = vec2_len(lean), across_m = blade.length_m * sinf(rad) / rad;
    const Vec3 tip = { foot.x + lean.x * across_m, foot.y + lean.y * across_m,
                       foot.z + blade.length_m * cosf(rad) };
    CHECK(foot.z > 0.3f); /* on the hill */
    const FinePos from = fine_cell(&frame, foot);
    const FinePos to = fine_cell(&frame, tip);
    CHECK(from.row - to.row > 5 && to.col - from.col > 5);
    const Grid *fine = &stage->out.fine;
    for (int32_t row = 0; row < fine->rows; row++) {
        const bool inside = row > to.row && row <= from.row;
        const bool outside = row < to.row || row > from.row;
        CHECK(!inside || inked_in_row(fine, row) > 0);
        CHECK(!outside || inked_in_row(fine, row) == 0);
    }
    for (int32_t col = 0; col < fine->cols; col++) {
        const bool inside = col >= from.col && col < to.col;
        const bool outside = col < from.col || col > to.col;
        CHECK(!inside || inked_in_col(fine, col) > 0);
        CHECK(!outside || inked_in_col(fine, col) == 0);
    }
}

static inline int32_t inked_in_row(const Grid *fine, int32_t row) {
    int32_t inked = 0;
    for (int32_t col = 0; col < fine->cols; col++) {
        inked += fine->cells[col + row * fine->cols].glyph != GLYPH_NONE;
    }
    return inked;
}

static inline int32_t inked_in_col(const Grid *fine, int32_t col) {
    int32_t inked = 0;
    for (int32_t row = 0; row < fine->rows; row++) {
        inked += fine->cells[col + row * fine->cols].glyph != GLYPH_NONE;
    }
    return inked;
}

static inline int32_t count_glyph(const Grid *grid, uint8_t glyph) {
    int32_t count = 0;
    for (int32_t i = 0; i < grid->cols * grid->rows; i++) {
        count += grid->cells[i].glyph == glyph;
    }
    return count;
}

static inline int32_t ink_count(const Grid *grid) {
    return grid->cols * grid->rows - count_glyph(grid, GLYPH_NONE);
}
#endif
