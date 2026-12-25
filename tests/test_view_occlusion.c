/* who hides whom: the resolve between the two grids, figures against figures, the ground
 * against figures in both views, and the side view's slab rule */
#include <math.h>

#include "check.h"

#include "view.h"
#include "view_grounds.h"
#include "view_occlusion_fixture.h"

#define WALK_COLS 40 /* room for one figure at the closest zoom: these tests draw thousands */
#define WALK_ROWS 48
#define WALK_STEP_M 0.03f /* a slow walk: every sub-cell phase of the feet gets its turn */

static void check_walking_north_is_never_cut(Sim *sim, float from_y_m, float to_y_m);

TEST(resolve_hides_figure_cells_behind_the_world_cell) {
    ViewOut out;
    REQUIRE(view_out_init(&out, 8, 4));
    const float ground_m = 5.0f;
    CellPos behind = { 4, 2 }, in_front = { 5, 2 }, tied = { 4, 3 }, just_behind = { 5, 3 };
    grid_put_depth(&out.world, (CellPos){ 2, 1 }, ground_m, INK);
    grid_put_depth(&out.fine, behind, ground_m + 1, INK);
    grid_put_depth(&out.fine, in_front, ground_m - 1, INK);
    grid_put_depth(&out.fine, tied, ground_m + 0.11f, INK);
    grid_put_depth(&out.fine, just_behind, ground_m + 0.14f, INK);
    view_resolve_occlusion(&out);
    const Grid *fine = &out.fine;
    int32_t cleared = behind.col + behind.row * fine->cols;
    /* a figure cell behind the world cell is emptied, depth included */
    CHECK(fine->cells[cleared].glyph == GLYPH_NONE && fine->depth_m[cleared] == DEPTH_FAR_M);
    /* a figure cell in front survives */
    CHECK_INT(fine->cells[in_front.col + in_front.row * fine->cols].glyph, INK.glyph);
    /* within the epsilon the figure wins the tie */
    CHECK_INT(fine->cells[tied.col + tied.row * fine->cols].glyph, INK.glyph);
    /* just beyond the epsilon it is hidden */
    CHECK_INT(fine->cells[just_behind.col + just_behind.row * fine->cols].glyph, GLYPH_NONE);
    /* the world cell stays: the figure cells left do not cover it */
    CHECK_INT(out.world.cells[2 + 1 * out.world.cols].glyph, INK.glyph);
    view_out_free(&out);
}

TEST(resolve_blanks_a_world_cell_under_a_block_of_figure_cells) {
    ViewOut out;
    REQUIRE(view_out_init(&out, 8, 4));
    CellPos covered = { 1, 1 }, part_covered = { 3, 1 };
    grid_put_flagged(&out.world, covered, 5.0f, (FlaggedCell){ INK, CELL_GHOST });
    grid_put_depth(&out.world, part_covered, 5.0f, INK);
    for (int32_t k = 0; k < FINE_SCALE * FINE_SCALE; k++) {
        CellPos offset = { k % FINE_SCALE, k / FINE_SCALE };
        grid_put_depth(&out.fine,
                       (CellPos){ covered.col * FINE_SCALE + offset.col,
                                  covered.row * FINE_SCALE + offset.row },
                       4.0f, INK);
        if (k > 0) {
            grid_put_depth(&out.fine,
                           (CellPos){ part_covered.col * FINE_SCALE + offset.col,
                                      part_covered.row * FINE_SCALE + offset.row },
                           4.0f, INK);
        }
    }
    view_resolve_occlusion(&out);
    int32_t blank = covered.col + covered.row * out.world.cols;
    /* a world cell under a full block of nearer figure cells is emptied */
    CHECK(out.world.cells[blank].glyph == GLYPH_NONE && out.world.depth_m[blank] == DEPTH_FAR_M &&
          out.world.flags[blank] == 0);
    /* one figure cell missing and the world cell still shows */
    CHECK_INT(out.world.cells[part_covered.col + part_covered.row * out.world.cols].glyph,
              INK.glyph);
    /* no figure cell was touched */
    CHECK(ink_count(&out.fine) == 2 * FINE_SCALE * FINE_SCALE - 1);
    view_out_free(&out);
}

/* the soil between blades of grass, however many blades stand before it: its crumbs go */
TEST(resolve_leaves_the_paper_of_a_covered_world_cell) {
    ViewOut out;
    REQUIRE(view_out_init(&out, 8, 4));
    const FlaggedCell soil = { cell_of('.', (Rgb){ 9, 8, 7 }),
                               (uint8_t)(CELL_SOLID | cell_paper(5)) };
    grid_put_flagged(&out.world, (CellPos){ 1, 1 }, 5.0f, soil);
    for (int32_t k = 0; k < FINE_SCALE * FINE_SCALE; k++) {
        const CellPos at = { FINE_SCALE + k % FINE_SCALE, FINE_SCALE + k / FINE_SCALE };
        grid_put_depth(&out.fine, at, 4.0f, INK);
    }
    view_resolve_occlusion(&out);
    const int32_t covered = 1 + out.world.cols;
    CHECK_INT(out.world.cells[covered].glyph, GLYPH_PAPER);
    CHECK_INT(out.world.cells[covered].g, 8);
    CHECK_INT(out.world.flags[covered], soil.flags);
    CHECK_INT(ink_count(&out.fine), FINE_SCALE * FINE_SCALE);
    view_out_free(&out);
}

TEST(resolve_leaves_cells_with_nothing_over_or_under_them) {
    ViewOut out;
    REQUIRE(view_out_init(&out, 8, 4));
    grid_put_depth(&out.world, (CellPos){ 0, 0 }, 5.0f, INK);
    for (int32_t col = 4; col < 4 + FINE_SCALE; col++) {
        for (int32_t row = 4; row < 4 + FINE_SCALE; row++) {
            grid_put_depth(&out.fine, (CellPos){ col, row }, 900.0f, INK);
        }
    }
    view_resolve_occlusion(&out);
    /* a world cell with nothing over it stays */
    CHECK_INT(ink_count(&out.world), 1);
    /* figure cells over an empty world cell stay, however far they are */
    CHECK(ink_count(&out.fine) == FINE_SCALE * FINE_SCALE);
    view_out_free(&out);
}

/* looking down, a standing figure's head is nearer the camera than its feet and no cell is
 * farther than the feet; from the side every cell is at the figure's y */
TEST(figure_depth_runs_from_its_feet_towards_its_head) {
    const float tolerance_m = 1e-3f;
    Vec3 feet_at = { 20.03f, 20.01f, 0.3f }, head_at = { 20.03f, 20.01f, 0.3f + FIGURE_HEIGHT_M };
    Camera camera = { feet_at, feet_at, 8 };
    ViewScene scene = scene_looking_at(level_ground(), &camera, feet_at);
    ViewOut out;
    REQUIRE(view_out_init(&out, SCREEN_COLS, SCREEN_ROWS));
    for (int32_t v = 0; v < VIEW_KIND_COUNT; v++) {
        ViewFrame f = view_frame_make((ViewKind)v, &scene, &out.world);
        ScreenPos feet = view_project(&f, feet_at), head = view_project(&f, head_at);
        grid_clear(&out.fine);
        draw_figure_box(
            &out.fine, &f,
            (FigureBox){ feet_at, FIGURE_RADIUS_M, FIGURE_HEIGHT_M, 1, 0, FIGURE_PERSON });
        float nearest_m = DEPTH_FAR_M, farthest_m = -DEPTH_FAR_M;
        for (int32_t i = 0; i < out.fine.cols * out.fine.rows; i++) {
            if (out.fine.cells[i].glyph != GLYPH_NONE) {
                nearest_m = fminf(nearest_m, out.fine.depth_m[i]);
                farthest_m = fmaxf(farthest_m, out.fine.depth_m[i]);
            }
        }
        float row_step_m = (feet.depth_m - head.depth_m) / ((feet.row - head.row) * FINE_SCALE);
        /* the bottom row is at the feet's depth */
        CHECK(fabsf(farthest_m - feet.depth_m) < tolerance_m);
        /* the top row is within a row of the head's depth */
        CHECK(nearest_m >= head.depth_m - tolerance_m && nearest_m <= head.depth_m + row_step_m);
    }
    view_out_free(&out);
}

TEST(figures_hide_each_other_in_any_draw_order) {
    Camera camera = { { 20, 20, 0 }, { 20, 20, 0 }, 16 };
    ViewScene scene = scene_looking_at(level_ground(), &camera, (Vec3){ 20, 20, 0 });
    FigureBox near_box = { { 20, 19.5f, 0 }, 0.3f, 1.0f, 1, 0, FIGURE_PERSON };
    FigureBox far_box = { { 20.2f, 20.2f, 0 }, 0.3f, 1.7f, 0.5f, 0, FIGURE_PERSON };
    ViewOut a, b;
    REQUIRE(view_out_init(&a, SCREEN_COLS, SCREEN_ROWS));
    if (!CHECK(view_out_init(&b, SCREEN_COLS, SCREEN_ROWS))) {
        view_out_free(&a);
        return;
    }
    for (int32_t v = 0; v < VIEW_KIND_COUNT; v++) {
        ViewFrame f = view_frame_make((ViewKind)v, &scene, &a.world);
        grid_clear(&a.fine);
        grid_clear(&b.fine);
        draw_figure_box(&a.fine, &f, near_box);
        draw_figure_box(&a.fine, &f, far_box);
        draw_figure_box(&b.fine, &f, far_box);
        draw_figure_box(&b.fine, &f, near_box);
        int32_t single = ink_count(&b.fine);
        grid_clear(&b.fine);
        draw_figure_box(&b.fine, &f, far_box);
        /* the two boxes overlap without one hiding the other whole */
        CHECK(single > ink_count(&b.fine));
        draw_figure_box(&b.fine, &f, near_box);
        /* near first or far first: the same picture */
        CHECK(grid_hash(&a.fine) == grid_hash(&b.fine));
    }
    view_out_free(&a);
    view_out_free(&b);
}

/* a low figure in the wall's shadow is gone; close in front of the wall, where her head is
 * drawn over its face, and on top of it, she is whole */
TEST(topdown_wall_hides_a_figure_behind_it_only) {
    static Sim wall, level;
    ground_level(&level, 0);
    ground_wall(&wall);
    ViewOut out;
    REQUIRE(view_out_init(&out, SCREEN_COLS, SCREEN_ROWS));
    for (int32_t zoom = 0; zoom < ZOOM_STEPS; zoom++) {
        Shot low = { VIEW_TOPDOWN, ZOOM_CPM[zoom], LOW_HEIGHT_M };
        Shot tall = { VIEW_TOPDOWN, ZOOM_CPM[zoom], FIGURE_HEIGHT_M };
        Vec3 behind = { 40, WALL_NORTH_POST + 1.3f, 0 };
        Vec3 in_front = { 40, WALL_SOUTH_POST - 1.1f, 0 };
        Vec3 on_top = { 40, WALL_SOUTH_POST + 1.0f, WALL_HEIGHT_M };
        int32_t whole = bare_figure_cells(tall, &out);
        /* a figure on level ground is whole */
        CHECK(draw_one_figure(&level, tall, (Vec3){ 40, 40, 0 }, &out) == whole);
        /* a low figure right behind the wall is hidden */
        CHECK_INT(draw_one_figure(&wall, low, behind, &out), 0);
        /* a figure close in front of the wall is whole */
        CHECK_INT(draw_one_figure(&wall, tall, in_front, &out), whole);
        /* a figure standing on the wall is whole */
        CHECK_INT(draw_one_figure(&wall, tall, on_top, &out), whole);
    }
    view_out_free(&out);
}

/* half in and half out of the picture at its right edge: the last column hides like any other */
TEST(topdown_wall_hides_a_figure_in_the_last_column) {
    static Sim wall;
    ground_wall(&wall);
    ViewOut out;
    REQUIRE(view_out_init(&out, SCREEN_COLS, SCREEN_ROWS));
    Vec3 behind = { 40, WALL_NORTH_POST + 1.3f, 0 };
    Camera camera = { behind, behind, 8 };
    camera.look_at.x = camera.prev_look_at.x = behind.x - (float)(SCREEN_COLS / 2) / 8;
    ViewScene scene = scene_looking_at(&wall, &camera, behind);
    world_add_entity(&wall.world, behind, FIGURE_RADIUS_M, LOW_HEIGHT_M);
    view_draw(VIEW_TOPDOWN, &scene, &out);
    CHECK_INT(ink_count(&out.fine), 0);
    ViewFrame f = view_frame_make(VIEW_TOPDOWN, &scene, &out.world);
    CHECK_INT(floor_to_i32(view_project(&f, behind).col), out.world.cols - 1);
    view_out_free(&out);
}

/* walking slowly over the hill along its north-south line, on the slope facing the camera and
 * on the one facing away, the ground she stands on never cuts into her: not in either view, not
 * at any zoom, so nothing flickers at her feet */
TEST(figure_walking_over_the_hill_is_never_cut) {
    static Sim hill;
    ground_hill(&hill);
    check_walking_north_is_never_cut(&hill, HILL_Y_M - 8, HILL_Y_M + 8);
}

/* from the level ground in front of it, over its foot, up the face and onto the top */
TEST(figure_climbing_a_steep_face_is_never_cut) {
    static Sim cliff;
    static const float SLOPES[] = { 1.2f, 2.0f, 5.0f }; /* 50, 63 and 79 degrees */
    for (int32_t i = 0; i < (int32_t)(sizeof SLOPES / sizeof SLOPES[0]); i++) {
        ground_cliff(&cliff, CLIFF_FOOT_Y_M, SLOPES[i]);
        check_walking_north_is_never_cut(&cliff, CLIFF_FOOT_Y_M - 1,
                                         CLIFF_FOOT_Y_M + CLIFF_RUN_M + 1);
    }
}

/* in both views, at every zoom */
static void check_walking_north_is_never_cut(Sim *sim, float from_y_m, float to_y_m) {
    ViewOut out;
    REQUIRE(view_out_init(&out, WALK_COLS, WALK_ROWS));
    for (int32_t shot_index = 0; shot_index < VIEW_KIND_COUNT * ZOOM_STEPS; shot_index++) {
        Shot shot = { (ViewKind)(shot_index / ZOOM_STEPS), ZOOM_CPM[shot_index % ZOOM_STEPS],
                      FIGURE_HEIGHT_M };
        int32_t whole = bare_figure_cells(shot, &out), cut_into = 0;
        for (float y = from_y_m; y < to_y_m; y += WALK_STEP_M) {
            Vec3 feet = { HILL_X_M, y, terrain_height(&sim->terrain, HILL_X_M, y) };
            cut_into += draw_one_figure(sim, shot, feet, &out) != whole;
        }
        CHECK_INT(cut_into, 0);
    }
    view_out_free(&out);
}
