#include "check.h"

#include <math.h>

#include "sim.h"
#include "view.h"

#define SEED 1
#define SCREEN_COLS 40
#define SCREEN_ROWS 20
#define CELLS_PER_METRE 8.0f
#define ROWS_PER_METRE (CELLS_PER_METRE / CELL_ASPECT)
#define GROUND_POSTS 64 /* flat, and wider than the stage shows around the camera */
#define CAMERA_X_M 20.0f
#define CAMERA_Y_M 20.0f
#define RADIUS_M 0.3f
#define HEIGHT_M 1.7f
#define FIGURE_WIDTH_CELLS 10 /* ceil(2 * RADIUS_M * CELLS_PER_METRE * FINE_SCALE) */
#define SIDE_HALF_BRIGHTNESS_DEPTH_M 20.0f
#define CELL_CROSSING_STEPS 128
#define CELL_CROSSING_STEP_M (1.0f / 512) /* 1/64 of a cell, exact in binary */
#define EPS_CELLS 1e-3f

typedef struct {
    Sim sim;
    Camera camera;
    ViewOut out;
} Stage;

typedef struct {
    int32_t left, right, top, bottom, cells;
} CellBox;

static bool stage_setup(Stage *fixture);
static void stage_teardown(Stage *fixture);
static Entity *add_marker(Stage *stage, Vec3 at);
static void draw(Stage *stage, ViewKind kind, float alpha);
static CellBox inked_box(const Grid *grid);
static int32_t inked_cells(const Grid *grid);
static int32_t surface_row(const Grid *world, int32_t col);
static void check_marker_is_centred_on_the_camera_column(Stage *stage, ViewKind kind);
static void check_scroll_is_a_fraction_of_a_cell(Stage *stage, ViewKind kind);
static void check_figure_follows_alpha(Stage *stage, ViewKind kind);
static void check_fixed_point_never_jumps_while_the_camera_pans_east(Stage *stage, ViewKind kind);

FIXTURE(Stage, stage_setup, stage_teardown)

TEST_F(Stage, topdown_marker_is_centred_on_the_camera_column) {
    check_marker_is_centred_on_the_camera_column(fixture, VIEW_TOPDOWN);
}

TEST_F(Stage, side_marker_is_centred_on_the_camera_column) {
    check_marker_is_centred_on_the_camera_column(fixture, VIEW_SIDE);
}

TEST_F(Stage, topdown_feet_are_on_the_camera_row) {
    add_marker(fixture, (Vec3){ CAMERA_X_M, CAMERA_Y_M, 0 });
    draw(fixture, VIEW_TOPDOWN, 1.0f);
    CHECK_INT(inked_box(&fixture->out.fine).bottom, fixture->out.world.rows / 2 * FINE_SCALE);
}

TEST_F(Stage, topdown_height_lifts_the_figure_up_the_screen) {
    Entity *marker = add_marker(fixture, (Vec3){ CAMERA_X_M, CAMERA_Y_M, 0 });
    draw(fixture, VIEW_TOPDOWN, 1.0f);
    int32_t on_the_ground = inked_box(&fixture->out.fine).bottom;
    marker->pos.z = marker->prev.z = 1.0f;
    draw(fixture, VIEW_TOPDOWN, 1.0f);
    CHECK(inked_box(&fixture->out.fine).bottom < on_the_ground);
}

TEST_F(Stage, side_feet_stand_on_the_ground_line) {
    add_marker(fixture, (Vec3){ CAMERA_X_M, CAMERA_Y_M, 0 });
    draw(fixture, VIEW_SIDE, 1.0f);
    int32_t ground_row = surface_row(&fixture->out.world, fixture->out.world.cols / 2);
    CHECK_INT(inked_box(&fixture->out.fine).bottom, ground_row * FINE_SCALE);
}

TEST_F(Stage, side_figure_is_as_tall_as_the_entity) {
    add_marker(fixture, (Vec3){ CAMERA_X_M, CAMERA_Y_M, 0 });
    draw(fixture, VIEW_SIDE, 1.0f);
    CellBox box = inked_box(&fixture->out.fine);
    CHECK_INT(box.bottom - box.top + 1, (int32_t)ceilf(HEIGHT_M * ROWS_PER_METRE * FINE_SCALE));
}

TEST_F(Stage, side_one_metre_up_is_one_metre_of_rows_higher) {
    Entity *marker = add_marker(fixture, (Vec3){ CAMERA_X_M, CAMERA_Y_M, 0 });
    draw(fixture, VIEW_SIDE, 1.0f);
    int32_t on_the_ground = inked_box(&fixture->out.fine).bottom;
    marker->pos.z = marker->prev.z = 1.0f;
    draw(fixture, VIEW_SIDE, 1.0f);
    CHECK_INT(on_the_ground - inked_box(&fixture->out.fine).bottom,
              (int32_t)(ROWS_PER_METRE * FINE_SCALE));
}

TEST_F(Stage, topdown_level_ground_has_no_hole) {
    draw(fixture, VIEW_TOPDOWN, 1.0f);
    const Grid *world = &fixture->out.world;
    int32_t holes = 0;
    for (int32_t i = 0; i < world->cols * world->rows; i++) {
        holes += world->cells[i].glyph == GLYPH_NONE;
    }
    CHECK_INT(holes, 0);
}

TEST_F(Stage, side_ground_fills_every_cell_from_the_surface_down) {
    draw(fixture, VIEW_SIDE, 1.0f);
    const Grid *world = &fixture->out.world;
    int32_t ground_row = surface_row(world, 0);
    CHECK(ground_row > 0 && ground_row < world->rows);
    CHECK_INT(inked_cells(world), world->cols * (world->rows - ground_row));
    for (int32_t col = 0; col < world->cols; col++) {
        CHECK_INT(surface_row(world, col), ground_row);
    }
}

TEST_F(Stage, topdown_scroll_is_a_fraction_of_a_cell) {
    check_scroll_is_a_fraction_of_a_cell(fixture, VIEW_TOPDOWN);
}

TEST_F(Stage, side_scroll_is_a_fraction_of_a_cell) {
    check_scroll_is_a_fraction_of_a_cell(fixture, VIEW_SIDE);
}

TEST_F(Stage, topdown_figure_follows_alpha_between_steps) {
    check_figure_follows_alpha(fixture, VIEW_TOPDOWN);
}

TEST_F(Stage, side_figure_follows_alpha_between_steps) {
    check_figure_follows_alpha(fixture, VIEW_SIDE);
}

/* The camera moved one metre on every axis in the last step, so half way between it looks at
 * (20.5, 20.5, 0.5): the marker at (20, 20, 0) is 4 columns left of the middle, and 2 rows for
 * the half metre north plus 1.4 for the half metre up (row 13.4, fine row 26) below it. */
TEST_F(Stage, topdown_picture_is_seen_from_the_camera_half_way_between_two_steps) {
    add_marker(fixture, (Vec3){ 20, 20, 0 });
    fixture->camera.look_at = (Vec3){ 21, 21, 1 };
    draw(fixture, VIEW_TOPDOWN, 0.5f);
    CellBox box = inked_box(&fixture->out.fine);
    CHECK_INT(box.left, (20 - 4) * 2 - 5);
    /* the grid starts on a whole row; the scroll holds the rest */
    CHECK_NEAR((float)box.bottom - 2 * fixture->out.scroll.y, 2 * (10 + 3.4), 1);
    CHECK_NEAR(fixture->out.scroll.y, 0.6, 1e-3);
}

/* the same from the side: north does not move the picture, half a metre up is 2 rows */
TEST_F(Stage, side_picture_is_seen_from_the_camera_half_way_between_two_steps) {
    add_marker(fixture, (Vec3){ 20, 21, 0 });
    fixture->camera.look_at = (Vec3){ 21, 21, 1 };
    draw(fixture, VIEW_SIDE, 0.5f);
    CellBox box = inked_box(&fixture->out.fine);
    CHECK_INT(box.left, (20 - 4) * 2 - 5);
    CHECK_INT(box.bottom, (15 + 2) * 2 - 1);
}

TEST_F(Stage, scroll_is_the_part_of_a_cell_the_camera_is_past_the_grid) {
    fixture->camera.look_at = (Vec3){ 20.03125f, 20.0625f, 0 }; /* 160.25 columns, 80.25 rows */
    fixture->camera.prev_look_at = fixture->camera.look_at;
    draw(fixture, VIEW_TOPDOWN, 1.0f);
    CHECK_NEAR(fixture->out.scroll.x, 0.25, 0.0);
    CHECK_NEAR(fixture->out.scroll.y, 0.75, 0.0); /* rows grow to the south */
    fixture->camera.look_at.z = fixture->camera.prev_look_at.z = 0.0625f;
    draw(fixture, VIEW_SIDE, 1.0f);
    CHECK_NEAR(fixture->out.scroll.x, 0.25, 0.0);
    CHECK_NEAR(fixture->out.scroll.y, 0.75, 0.0);
}

/* the slab runs from 3 m in front of the focus to 30 m behind it */
TEST_F(Stage, side_figure_outside_the_slab_is_not_drawn) {
    Entity *marker = add_marker(fixture, (Vec3){ CAMERA_X_M, 0, 0 });
    static const struct {
        float behind_m;
        bool drawn;
    } SPOTS[] = { { -3.5f, false }, { -2.5f, true }, { 29, true }, { 31, false } };
    for (int32_t i = 0; i < 4; i++) {
        marker->pos.y = marker->prev.y = CAMERA_Y_M + SPOTS[i].behind_m;
        draw(fixture, VIEW_SIDE, 1.0f);
        CHECK_INT(inked_cells(&fixture->out.fine) > 0, SPOTS[i].drawn);
    }
}

TEST_F(Stage, topdown_fixed_point_never_jumps_while_the_camera_pans_east) {
    check_fixed_point_never_jumps_while_the_camera_pans_east(fixture, VIEW_TOPDOWN);
}

TEST_F(Stage, side_fixed_point_never_jumps_while_the_camera_pans_east) {
    check_fixed_point_never_jumps_while_the_camera_pans_east(fixture, VIEW_SIDE);
}

/* the same as the pan east, on the other axis: screen rows grow to the south */
TEST_F(Stage, topdown_fixed_point_never_jumps_while_the_camera_pans_north) {
    add_marker(fixture, (Vec3){ CAMERA_X_M, CAMERA_Y_M, 0 });
    float rows_from_top = (float)(fixture->out.world.rows / 2);
    int32_t jumps = 0;
    for (int32_t i = 0; i < CELL_CROSSING_STEPS; i++) {
        float camera_y_m = CAMERA_Y_M - 0.25f + (float)i * CELL_CROSSING_STEP_M;
        fixture->camera.look_at.y = fixture->camera.prev_look_at.y = camera_y_m;
        draw(fixture, VIEW_TOPDOWN, 1.0f);
        float true_bottom =
            FINE_SCALE * ((camera_y_m - CAMERA_Y_M) * ROWS_PER_METRE + rows_from_top);
        float drawn_bottom =
            (float)inked_box(&fixture->out.fine).bottom - FINE_SCALE * fixture->out.scroll.y;
        float snap = true_bottom - drawn_bottom; /* the figure snaps down to a whole fine cell */
        jumps += !(snap > -EPS_CELLS && snap < 1 + EPS_CELLS);
    }
    CHECK_INT(jumps, 0);
}

/* both stand on the same spot of the screen; the far one is added last, so only the depth
 * sort can keep it behind */
TEST_F(Stage, side_nearer_entity_hides_a_farther_one_behind_it) {
    add_marker(fixture, (Vec3){ CAMERA_X_M, CAMERA_Y_M, 0 });
    draw(fixture, VIEW_SIDE, 1.0f);
    uint32_t near_alone = grid_hash(&fixture->out.fine);
    add_marker(fixture, (Vec3){ CAMERA_X_M, CAMERA_Y_M + 10.0f, 0 });
    draw(fixture, VIEW_SIDE, 1.0f);
    CHECK_INT(grid_hash(&fixture->out.fine), near_alone);
}

TEST_F(Stage, side_entity_20_m_deep_is_drawn_at_half_brightness) {
    Entity *marker = add_marker(fixture, (Vec3){ CAMERA_X_M, CAMERA_Y_M, 0 });
    draw(fixture, VIEW_SIDE, 1.0f);
    CellBox box = inked_box(&fixture->out.fine);
    int32_t centre =
        (box.left + box.right) / 2 + (box.top + box.bottom) / 2 * fixture->out.fine.cols;
    Cell at_the_camera = fixture->out.fine.cells[centre];
    marker->pos.y = marker->prev.y = CAMERA_Y_M + SIDE_HALF_BRIGHTNESS_DEPTH_M;
    draw(fixture, VIEW_SIDE, 1.0f);
    Cell deep = fixture->out.fine.cells[centre];
    CHECK(at_the_camera.r > 100);
    CHECK_INT(deep.r, at_the_camera.r / 2);
    CHECK_INT(deep.g, at_the_camera.g / 2);
    CHECK_INT(deep.b, at_the_camera.b / 2);
}

TEST(camera_follow_keeps_the_previous_look_at) {
    Camera camera = { { 3, 4, 5 }, { 0, 0, 0 }, CELLS_PER_METRE };
    camera_follow(&camera, (Vec3){ 10, 10, 10 }, 1.0f / 60);
    CHECK_NEAR(camera.prev_look_at.x, 3.0, 0.0);
    CHECK_NEAR(camera.prev_look_at.y, 4.0, 0.0);
    CHECK_NEAR(camera.prev_look_at.z, 5.0, 0.0);
}

TEST(camera_follow_closes_in_and_never_overshoots) {
    Camera camera = { { 0, 0, 0 }, { 0, 0, 0 }, CELLS_PER_METRE };
    int32_t steps_not_closer = 0, overshoots = 0;
    for (int32_t i = 0; i < 120; i++) {
        float before = camera.look_at.x;
        camera_follow(&camera, (Vec3){ 1, 0, 0 }, 1.0f / 60);
        steps_not_closer += !(camera.look_at.x > before);
        overshoots += camera.look_at.x > 1.0f;
    }
    CHECK_INT(steps_not_closer, 0);
    CHECK_INT(overshoots, 0);
    CHECK_NEAR(camera.look_at.x, 1.0, 0.01);
}

TEST(camera_follow_does_not_move_a_camera_on_its_target) {
    Camera camera = { { 5, 6, 7 }, { 5, 6, 7 }, CELLS_PER_METRE };
    camera_follow(&camera, (Vec3){ 5, 6, 7 }, 1.0f / 60);
    CHECK_NEAR(camera.look_at.x, 5.0, 0.0);
    CHECK_NEAR(camera.look_at.y, 6.0, 0.0);
    CHECK_NEAR(camera.look_at.z, 7.0, 0.0);
}

TEST(camera_at_interpolates_between_steps) {
    Camera camera = { { 2, 4, 8 }, { 0, 0, 0 }, CELLS_PER_METRE };
    Vec3 quarter = camera_at(&camera, 0.25f);
    CHECK_NEAR(quarter.x, 0.5, 1e-6);
    CHECK_NEAR(quarter.y, 1.0, 1e-6);
    CHECK_NEAR(quarter.z, 2.0, 1e-6);
}

TEST(entity_at_interpolates_between_steps) {
    Entity entity = { .pos = { 2, 4, 8 }, .prev = { 0, 0, 0 } };
    Vec3 quarter = entity_at(&entity, 0.25f);
    CHECK_NEAR(quarter.x, 0.5, 1e-6);
    CHECK_NEAR(quarter.y, 1.0, 1e-6);
    CHECK_NEAR(quarter.z, 2.0, 1e-6);
}

TEST(view_table_names_both_views) {
    CHECK(view_of(VIEW_TOPDOWN)->draw != view_of(VIEW_SIDE)->draw);
    CHECK(view_of(VIEW_TOPDOWN)->name[0] == 't');
    CHECK(view_of(VIEW_SIDE)->name[0] == 's');
}

static bool stage_setup(Stage *fixture) {
    SimConfig config = { .seed = SEED };
    if (!sim_init_with_terrain(&fixture->sim, &config, GROUND_POSTS, GROUND_POSTS)) {
        return false;
    }
    Vec3 look_at = { CAMERA_X_M, CAMERA_Y_M, 0 };
    fixture->camera = (Camera){ look_at, look_at, CELLS_PER_METRE };
    return view_out_init(&fixture->out, SCREEN_COLS, SCREEN_ROWS);
}

static void stage_teardown(Stage *fixture) {
    view_out_free(&fixture->out);
    sim_shutdown(&fixture->sim);
}

static Entity *add_marker(Stage *stage, Vec3 at) {
    int32_t index = world_add_entity(&stage->sim.world, at, RADIUS_M, HEIGHT_M);
    return &stage->sim.world.ents[index];
}

static void draw(Stage *stage, ViewKind kind, float alpha) {
    Vec3 focus = camera_at(&stage->camera, alpha);
    ViewScene scene = { &stage->sim, &stage->camera, alpha, focus, NULL, 0 };
    view_draw(kind, &scene, &stage->out);
}

static CellBox inked_box(const Grid *grid) {
    CellBox box = { grid->cols, -1, grid->rows, -1, 0 };
    for (int32_t row = 0; row < grid->rows; row++) {
        for (int32_t col = 0; col < grid->cols; col++) {
            if (grid->cells[col + row * grid->cols].glyph == GLYPH_NONE) {
                continue;
            }
            box.left = col < box.left ? col : box.left;
            box.right = col > box.right ? col : box.right;
            box.top = row < box.top ? row : box.top;
            box.bottom = row > box.bottom ? row : box.bottom;
            box.cells++;
        }
    }
    return box;
}

static int32_t inked_cells(const Grid *grid) {
    return inked_box(grid).cells;
}

/* the first inked row of a column, from the top; the grid's row count when there is none */
static int32_t surface_row(const Grid *world, int32_t col) {
    int32_t row = 0;
    while (row < world->rows && world->cells[col + row * world->cols].glyph == GLYPH_NONE) {
        row++;
    }
    return row;
}

static void check_marker_is_centred_on_the_camera_column(Stage *stage, ViewKind kind) {
    add_marker(stage, (Vec3){ CAMERA_X_M, CAMERA_Y_M, 0 });
    draw(stage, kind, 1.0f);
    CellBox box = inked_box(&stage->out.fine);
    int32_t camera_col = stage->out.world.cols / 2 * FINE_SCALE;
    CHECK_INT(box.right - box.left + 1, FIGURE_WIDTH_CELLS);
    CHECK_INT(box.left, camera_col - FIGURE_WIDTH_CELLS / 2);
    CHECK_INT(box.cells, FIGURE_WIDTH_CELLS * (box.bottom - box.top + 1));
}

static void check_scroll_is_a_fraction_of_a_cell(Stage *stage, ViewKind kind) {
    int32_t out_of_range = 0;
    for (int32_t i = 0; i < CELL_CROSSING_STEPS; i++) {
        float offset_m = (float)i * CELL_CROSSING_STEP_M;
        stage->camera.look_at = (Vec3){ CAMERA_X_M + offset_m, CAMERA_Y_M - offset_m, 0 };
        stage->camera.prev_look_at = stage->camera.look_at;
        draw(stage, kind, 1.0f);
        Vec2 scroll = stage->out.scroll;
        out_of_range += !(scroll.x >= 0 && scroll.x < 1 && scroll.y >= 0 && scroll.y < 1);
    }
    CHECK_INT(out_of_range, 0);
}

/* the entity moved one metre east in the last step; the camera stood still */
static void check_figure_follows_alpha(Stage *stage, ViewKind kind) {
    Entity *marker = add_marker(stage, (Vec3){ CAMERA_X_M, CAMERA_Y_M, 0 });
    marker->pos.x = CAMERA_X_M + 1.0f;
    int32_t cells_per_metre = (int32_t)(CELLS_PER_METRE * FINE_SCALE);
    draw(stage, kind, 0.0f);
    int32_t at_the_previous_step = inked_box(&stage->out.fine).left;
    draw(stage, kind, 0.5f);
    CHECK_INT(inked_box(&stage->out.fine).left - at_the_previous_step, cells_per_metre / 2);
    draw(stage, kind, 1.0f);
    CHECK_INT(inked_box(&stage->out.fine).left - at_the_previous_step, cells_per_metre);
}

/* The camera pans east in steps of 1/64 cell across two cell edges. On screen (grid cell
 * minus sub-cell scroll) a point that stands still in the world must stay within the one
 * fine cell the figure snaps to: the whole-cell origin and the scroll move together. */
static void check_fixed_point_never_jumps_while_the_camera_pans_east(Stage *stage, ViewKind kind) {
    add_marker(stage, (Vec3){ CAMERA_X_M, CAMERA_Y_M, 0 });
    float cols_from_left = (float)(stage->out.world.cols / 2);
    int32_t jumps = 0;
    for (int32_t i = 0; i < CELL_CROSSING_STEPS; i++) {
        float camera_x_m = CAMERA_X_M - 0.125f + (float)i * CELL_CROSSING_STEP_M;
        stage->camera.look_at.x = stage->camera.prev_look_at.x = camera_x_m;
        draw(stage, kind, 1.0f);
        float true_left =
            FINE_SCALE * ((CAMERA_X_M - camera_x_m) * CELLS_PER_METRE + cols_from_left) -
            FIGURE_WIDTH_CELLS / 2;
        float drawn_left =
            (float)inked_box(&stage->out.fine).left - FINE_SCALE * stage->out.scroll.x;
        float snap = true_left - drawn_left; /* the figure snaps left to a whole fine cell */
        jumps += !(snap > -EPS_CELLS && snap < 1 + EPS_CELLS);
    }
    CHECK_INT(jumps, 0);
}
