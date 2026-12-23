#include "check.h"

#include <math.h>

#include "eye.h"
#include "grass_blade.h"
#include "grass_draw.h"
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

typedef struct {
    Sim sim; /* bare ground with a hill of 1.5 m close to the tuft */
    ViewOut out;
} Stage;

typedef struct {
    int32_t col, row;
} FinePos;

static bool stage_setup(Stage *fixture);
static void stage_teardown(Stage *fixture);
static void plant(Stage *stage, GroundCell cell, uint8_t cover, uint8_t length_cm);
static void plant_everywhere(Stage *stage, uint8_t length_cm);
static ViewFrame look(Stage *stage, ViewKind view, Vec3 look_at, float cpm);
static void draw(Stage *stage, ViewKind view, Vec3 look_at, float cpm);
static Vec3 foot_of(const Stage *stage, const GrassBlade *blade);
static FinePos fine_cell(const ViewFrame *frame, Vec3 p);
static uint8_t fine_glyph(const Stage *stage, FinePos at);
static int32_t inked_near(const Stage *stage, FinePos at);
static void check_blade_from_foot_to_tip(Stage *stage, ViewKind view, Vec2 sway);
static int32_t inked_in_col(const Grid *fine, int32_t col);
static int32_t inked_in_row(const Grid *fine, int32_t row);
static int32_t count_glyph(const Grid *grid, uint8_t glyph);
static int32_t ink_count(const Grid *grid);
static uint32_t shifted_hash(const Grid *fine, int32_t first_col);

FIXTURE(Stage, stage_setup, stage_teardown)

TEST_F(Stage, bare_ground_shows_no_blade_in_either_view) {
    draw(fixture, VIEW_TOPDOWN, LOOK_AT, CPM);
    CHECK_INT(ink_count(&fixture->out.fine), 0);
    draw(fixture, VIEW_SIDE, LOOK_AT, CPM);
    CHECK_INT(ink_count(&fixture->out.fine), 0);
}

TEST_F(Stage, topdown_blade_is_an_unbroken_line_from_its_foot_on_the_hill_to_its_tip) {
    check_blade_from_foot_to_tip(fixture, VIEW_TOPDOWN, (Vec2){ 0.4f, 0.3f });
}

TEST_F(Stage, side_blade_is_an_unbroken_line_from_its_foot_on_the_hill_to_its_tip) {
    check_blade_from_foot_to_tip(fixture, VIEW_SIDE, (Vec2){ 0.4f, 0.3f });
}

TEST_F(Stage, blade_that_leans_far_is_an_unbroken_line_too) {
    check_blade_from_foot_to_tip(fixture, VIEW_SIDE, (Vec2){ 0.9f, 0 });
}

/* the lines in the views' layer lists */
TEST_F(Stage, both_views_show_the_meadow_and_the_one_from_above_its_shade) {
    const Camera camera = { LOOK_AT, LOOK_AT, CPM };
    const ViewScene scene = { &fixture->sim, &camera, 1.0f, LOOK_AT, 0 };
    plant_everywhere(fixture, 60);
    view_draw(VIEW_TOPDOWN, &scene, &fixture->out);
    CHECK(count_glyph(&fixture->out.fine, GLYPH_STROKE_BAR) > 100);
    CHECK(count_glyph(&fixture->out.world, GLYPH_FILL) > 100);
    view_draw(VIEW_SIDE, &scene, &fixture->out);
    CHECK(count_glyph(&fixture->out.fine, GLYPH_STROKE_BAR) > 100);
}

/* 40 degrees of lean are far more than any blade's own droop. From above, a blade that leans to the
 * south as well may bend back down the picture at its very tip: a few of the other slant. */
TEST_F(Stage, blades_slant_the_way_the_grass_leans) {
    const uint8_t hair_east = '/' - GLYPH_FIRST, hair_west = '\\' - GLYPH_FIRST;
    const ViewKind views[] = { VIEW_TOPDOWN, VIEW_SIDE };
    const float leans[] = { 0.7f, -0.7f };
    const Grid *fine = &fixture->out.fine;
    plant_everywhere(fixture, 60);
    for (int32_t i = 0; i < 4; i++) {
        grass_pluck(&fixture->sim.grass, (Vec2){ leans[i / 2], 0 });
        draw(fixture, views[i % 2], LOOK_AT, CPM);
        const int32_t east = count_glyph(fine, GLYPH_STROKE_SLASH) + count_glyph(fine, hair_east);
        const int32_t west =
            count_glyph(fine, GLYPH_STROKE_BACKSLASH) + count_glyph(fine, hair_west);
        CHECK(count_glyph(fine, i < 2 ? GLYPH_STROKE_SLASH : GLYPH_STROKE_BACKSLASH) > 100);
        CHECK(count_glyph(fine, i < 2 ? hair_east : hair_west) > 100);
        CHECK(i < 2 ? west * 20 < east : east * 20 < west);
    }
}

TEST_F(Stage, grass_pressed_to_the_ground_is_drawn_flat) {
    plant_everywhere(fixture, 60);
    grass_pluck(&fixture->sim.grass, (Vec2){ GRASS_MAX_LEAN_RAD, 0 });
    draw(fixture, VIEW_SIDE, LOOK_AT, CPM);
    const int32_t flat = count_glyph(&fixture->out.fine, '_' - GLYPH_FIRST);
    CHECK(flat > ink_count(&fixture->out.fine) * 7 / 10);
}

/* the same blades in the same places, two figure cells further left */
TEST_F(Stage, meadow_does_not_swim_when_the_camera_moves) {
    const float one_column_m = 1 / CPM;
    grass_sow(&fixture->sim.grass, &fixture->sim.terrain);
    draw(fixture, VIEW_TOPDOWN, LOOK_AT, CPM);
    CHECK(ink_count(&fixture->out.fine) > 1000);
    const uint32_t before = shifted_hash(&fixture->out.fine, FINE_SCALE);
    draw(fixture, VIEW_TOPDOWN, (Vec3){ LOOK_AT.x + one_column_m, LOOK_AT.y, 0 }, CPM);
    CHECK(shifted_hash(&fixture->out.fine, 0) == before);
}

/* two steps of a pluck at alpha 1 differ; alpha 0 of the later one is the earlier one */
TEST_F(Stage, picture_between_two_steps_lies_between_them) {
    plant_everywhere(fixture, 60);
    Grass *grass = &fixture->sim.grass;
    grass_pluck(grass, (Vec2){ 1.0f, 0 });
    for (int32_t i = 0; i < 4; i++) {
        grass_step(grass, SIM_DT_S);
    }
    ViewFrame frame = look(fixture, VIEW_SIDE, LOOK_AT, CPM);
    const int32_t i = grass_sway_index(grass, TUFT);
    const float lean = grass->lean_x[i], rate = grass->rate_x[i];
    grass_draw_side(grass, &fixture->sim.terrain, &frame, &fixture->out);
    const uint32_t at_step = grid_hash(&fixture->out.fine);
    for (int32_t cell = 0; cell < GROUND_ACTIVE_COLS * GROUND_ACTIVE_ROWS; cell++) {
        grass->lean_x[cell] += grass->rate_x[cell] * SIM_DT_S; /* where the next step might be */
    }
    CHECK_NEAR(grass->lean_x[i], lean + rate / 60, 1e-6);
    frame = look(fixture, VIEW_SIDE, LOOK_AT, CPM);
    grass_draw_side(grass, &fixture->sim.terrain, &frame, &fixture->out);
    CHECK(grid_hash(&fixture->out.fine) != at_step);
    frame = look(fixture, VIEW_SIDE, LOOK_AT, CPM);
    frame.alpha = 0;
    grass_draw_side(grass, &fixture->sim.terrain, &frame, &fixture->out);
    CHECK(grid_hash(&fixture->out.fine) == at_step);
}

/* thin things let the sky through and shine by no light of their own */
TEST_F(Stage, blades_carry_no_flag_but_the_ghosts) {
    plant_everywhere(fixture, 90);
    const Grid *fine = &fixture->out.fine;
    draw(fixture, VIEW_SIDE, LOOK_AT, CPM);
    int32_t ghosts = 0, others = 0, ghosts_behind = 0;
    for (int32_t i = 0; i < fine->cols * fine->rows; i++) {
        ghosts += fine->flags[i] == CELL_GHOST;
        others += fine->flags[i] != 0 && fine->flags[i] != CELL_GHOST;
        /* they stand in front of her; a tip may lean a little further */
        ghosts_behind += fine->flags[i] != 0 && fine->depth_m[i] > LOOK_AT.y + 0.5f;
    }
    CHECK(ghosts > 50); /* 0.9 m in front of the hero reaches over the 0.6 m that may cover her */
    CHECK_INT(others, 0);
    CHECK_INT(ghosts_behind, 0);
}

TEST_F(Stage, low_grass_in_front_of_the_hero_is_drawn_solid) {
    plant_everywhere(fixture, 15);
    const Grid *fine = &fixture->out.fine;
    draw(fixture, VIEW_SIDE, LOOK_AT, CPM);
    int32_t in_front = 0, flagged = 0;
    for (int32_t i = 0; i < fine->cols * fine->rows; i++) {
        in_front += fine->depth_m[i] < LOOK_AT.y;
        flagged += fine->flags[i] != 0;
    }
    CHECK(in_front > 50);
    CHECK_INT(flagged, 0);
}

/* a map of the island would be 16 million tufts, each less than a cell */
TEST_F(Stage, nothing_is_drawn_when_a_blade_is_smaller_than_a_cell) {
    plant_everywhere(fixture, 60);
    draw(fixture, VIEW_TOPDOWN, LOOK_AT, 2.0f);
    CHECK_INT(ink_count(&fixture->out.fine), 0);
    CHECK_INT(count_glyph(&fixture->out.world, GLYPH_FILL), 0);
}

/* the soil in the shade */

TEST_F(Stage, ground_is_darkest_under_the_thickest_grass_and_keeps_its_depth) {
    const ViewFrame frame = look(fixture, VIEW_TOPDOWN, LOOK_AT, CPM);
    Grid *world = &fixture->out.world;
    for (int32_t i = 0; i < world->cols * world->rows; i++) {
        const float row = (float)(i / world->cols) + 0.5f;
        world->depth_m[i] = frame.origin.y - row / frame.rpm; /* level ground at sea level */
    }
    const GroundRect patch = { TUFT.ix - 4, TUFT.iy - 4, TUFT.ix + 5, TUFT.iy + 5 };
    for (int32_t iy = patch.iy0; iy < patch.iy1; iy++) {
        for (int32_t ix = patch.ix0; ix < patch.ix1; ix++) {
            plant(fixture, (GroundCell){ ix, iy }, ix < TUFT.ix ? 80 : FULL_COVER, 60);
        }
    }
    grass_shade_ground(&fixture->sim.grass, &frame, world);
    const Vec2 middle = ground_cell_centre(TUFT);
    const ScreenPos full = view_project(&frame, (Vec3){ middle.x + 0.5f, middle.y, 0 });
    const ScreenPos thin = view_project(&frame, (Vec3){ middle.x - 0.6f, middle.y, 0 });
    const ScreenPos bare = view_project(&frame, (Vec3){ middle.x + 3, middle.y, 0 });
    const int32_t row_start = floor_to_i32(full.row) * world->cols;
    const Cell under_full = world->cells[row_start + floor_to_i32(full.col)];
    const Cell under_thin = world->cells[row_start + floor_to_i32(thin.col)];
    CHECK_INT(under_full.glyph, GLYPH_FILL);
    CHECK_INT(under_thin.glyph, GLYPH_FILL);
    CHECK_NEAR(under_full.g, 27 * 0.2, 1);
    CHECK_NEAR(under_thin.g, 27 * (1 - 0.8 * 80 / 255), 1);
    CHECK_INT(world->cells[row_start + floor_to_i32(bare.col)].glyph, GLYPH_NONE);
    CHECK_NEAR(world->depth_m[row_start + floor_to_i32(full.col)],
               frame.origin.y - (floorf(full.row) + 0.5f) / frame.rpm, 0);
}

/* or there would be a line where the shade begins: the faintest shade is the empty ground's own
 * colour in any light */
TEST_F(Stage, faintest_shade_has_the_colour_of_empty_ground) {
    const ViewFrame frame = look(fixture, VIEW_TOPDOWN, LOOK_AT, CPM);
    Grid *world = &fixture->out.world;
    for (int32_t i = 0; i < world->cols * world->rows; i++) {
        world->depth_m[i] = LOOK_AT.y;
    }
    for (int32_t i = 0; i < fixture->sim.ground.cols * fixture->sim.ground.rows; i++) {
        fixture->sim.grass.cover[i] = 1;
    }
    grass_shade_ground(&fixture->sim.grass, &frame, world);
    const Cell faint = world->cells[world->cols * (world->rows / 2) + world->cols / 2];
    const Eye eye = eye_used_to(sim_sky(&fixture->sim));
    const GlrGrade grade = eye_grade(&eye, sim_sky(&fixture->sim), NIGHT_DARK, VIEW_TOPDOWN);
    CHECK_REL(pow(faint.r / 255.0, 2.2), grade.matter.r / grade.light.r, 0.12);
    CHECK_REL(pow(faint.g / 255.0, 2.2), grade.matter.g / grade.light.g, 0.12);
    CHECK_REL(pow(faint.b / 255.0, 2.2), grade.matter.b / grade.light.b, 0.12);
}

static bool stage_setup(Stage *fixture) {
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

static void stage_teardown(Stage *fixture) {
    view_out_free(&fixture->out);
    sim_shutdown(&fixture->sim);
}

static void plant(Stage *stage, GroundCell cell, uint8_t cover, uint8_t length_cm) {
    const Grass *grass = &stage->sim.grass;
    const int32_t i = ground_index(grass->grid, cell.ix, cell.iy);
    grass->species[i] = GRASS_IMPERATA;
    grass->cover[i] = cover;
    grass->length_cm[i] = grass->max_length_cm[i] = length_cm;
}

static void plant_everywhere(Stage *stage, uint8_t length_cm) {
    const GroundRect all = ground_bounds(&stage->sim.ground);
    for (int32_t iy = all.iy0; iy < all.iy1; iy++) {
        for (int32_t ix = all.ix0; ix < all.ix1; ix++) {
            plant(stage, (GroundCell){ ix, iy }, FULL_COVER, length_cm);
        }
    }
}

/* the frame of a camera at look_at, over cleared grids */
static ViewFrame look(Stage *stage, ViewKind view, Vec3 look_at, float cpm) {
    const Camera camera = { look_at, look_at, cpm };
    const ViewScene scene = { &stage->sim, &camera, 1.0f, look_at, 0 };
    grid_clear(&stage->out.world);
    grid_clear(&stage->out.fine);
    return view_frame_make(view, &scene, &stage->out.world);
}

static void draw(Stage *stage, ViewKind view, Vec3 look_at, float cpm) {
    const ViewFrame frame = look(stage, view, look_at, cpm);
    if (view == VIEW_TOPDOWN) {
        grass_shade_ground(&stage->sim.grass, &frame, &stage->out.world);
        grass_draw_topdown(&stage->sim.grass, &stage->sim.terrain, &frame, &stage->out);
    } else {
        grass_draw_side(&stage->sim.grass, &stage->sim.terrain, &frame, &stage->out);
    }
}

static Vec3 foot_of(const Stage *stage, const GrassBlade *blade) {
    const Vec2 at = blade->foot_m;
    return (Vec3){ at.x, at.y, terrain_height(&stage->sim.terrain, at.x, at.y) };
}

static FinePos fine_cell(const ViewFrame *frame, Vec3 p) {
    const ScreenPos s = view_project(frame, p);
    return (FinePos){ floor_to_i32(s.col * FINE_SCALE), floor_to_i32(s.row * FINE_SCALE) };
}

static uint8_t fine_glyph(const Stage *stage, FinePos at) {
    return stage->out.fine.cells[at.col + at.row * stage->out.fine.cols].glyph;
}

/* ink in the cell or in one that touches it */
static int32_t inked_near(const Stage *stage, FinePos at) {
    int32_t inked = 0;
    for (int32_t i = 0; i < 9; i++) {
        inked += fine_glyph(stage, (FinePos){ at.col + i % 3 - 1, at.row + i / 3 - 1 }) != 0;
    }
    return inked;
}

/* One tuft on the flank of the hill that shows one blade, which leans by `sway` more than by its
 * own droop. Its tip is worked out here with sines. */
static void check_blade_from_foot_to_tip(Stage *stage, ViewKind view, Vec2 sway) {
    /* the hero stands just in front of the blade: then the side view thins nothing out */
    const Vec3 look_at = { LOOK_AT.x, (float)TUFT.iy * GROUND_CELL_M, 0 };
    plant(stage, TUFT, ONE_BLADE_COVER, 90);
    grass_pluck(&stage->sim.grass, sway);
    const ViewFrame frame = look(stage, view, look_at, CPM);
    draw(stage, view, look_at, CPM);
    const GrassBlade blade = grass_blade(stage->sim.grass.seed, TUFT, 0, 0.9f);
    const Vec3 foot = foot_of(stage, &blade);
    const Vec2 lean = vec2_add(blade.rest_lean_rad, sway);
    const float rad = vec2_len(lean), across_m = blade.length_m * sinf(rad) / rad;
    const Vec3 tip = { foot.x + lean.x * across_m, foot.y + lean.y * across_m,
                       foot.z + blade.length_m * cosf(rad) };
    CHECK(foot.z > 0.3f); /* on the hill */
    const FinePos from = fine_cell(&frame, foot), to = fine_cell(&frame, tip);
    CHECK(inked_near(stage, from) > 0);
    CHECK(inked_near(stage, to) > 0);
    CHECK(from.row - to.row > 5 && to.col - from.col > 5);
    const Grid *fine = &stage->out.fine;
    for (int32_t row = 0; row < fine->rows; row++) {
        const bool inside = row > to.row && row < from.row;
        const bool outside = row < to.row - 1 || row > from.row + 1;
        CHECK(!inside || inked_in_row(fine, row) > 0);
        CHECK(!outside || inked_in_row(fine, row) == 0);
    }
    for (int32_t col = 0; col < fine->cols; col++) {
        const bool inside = col > from.col && col < to.col;
        const bool outside = col < from.col - 1 || col > to.col + 1;
        CHECK(!inside || inked_in_col(fine, col) > 0);
        CHECK(!outside || inked_in_col(fine, col) == 0);
    }
}

static int32_t inked_in_row(const Grid *fine, int32_t row) {
    int32_t inked = 0;
    for (int32_t col = 0; col < fine->cols; col++) {
        inked += fine->cells[col + row * fine->cols].glyph != GLYPH_NONE;
    }
    return inked;
}

static int32_t inked_in_col(const Grid *fine, int32_t col) {
    int32_t inked = 0;
    for (int32_t row = 0; row < fine->rows; row++) {
        inked += fine->cells[col + row * fine->cols].glyph != GLYPH_NONE;
    }
    return inked;
}

static int32_t count_glyph(const Grid *grid, uint8_t glyph) {
    int32_t count = 0;
    for (int32_t i = 0; i < grid->cols * grid->rows; i++) {
        count += grid->cells[i].glyph == glyph;
    }
    return count;
}

static int32_t ink_count(const Grid *grid) {
    return grid->cols * grid->rows - count_glyph(grid, GLYPH_NONE);
}

/* of the part of the picture that two cameras one world column apart both see, away from the
 * edges */
static uint32_t shifted_hash(const Grid *fine, int32_t first_col) {
    uint32_t hash = 0;
    for (int32_t row = 0; row < fine->rows; row++) {
        for (int32_t col = 0; col < fine->cols - FINE_SCALE; col++) {
            const Cell cell = fine->cells[first_col + col + row * fine->cols];
            hash =
                hash_u32(hash ^ (uint32_t)(cell.glyph << 24 | cell.r << 16 | cell.g << 8 | cell.b));
        }
    }
    return hash;
}
