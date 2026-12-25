#include <math.h>

#include "check.h"

#include "grass_draw_fixture.h"
#include "grass_fixture.h"
#include "view.h"

FIXTURE(Stage, stage_setup, stage_teardown)

TEST_F(Stage, side_blade_is_an_unbroken_line_from_its_foot_on_the_hill_to_its_tip) {
    check_blade_from_foot_to_tip(fixture, VIEW_SIDE, (Vec2){ 0.4f, 0.3f });
}

/* the picture is wider than the awake ground when it is zoomed out */
TEST_F(Stage, grass_beyond_the_awake_ground_leans_like_the_last_awake_tufts) {
    Grass *grass = &fixture->sim.grass;
    plant_everywhere(fixture, 60);
    grass_pluck(grass, (Vec2){ 0.7f, 0 });
    draw(fixture, VIEW_TOPDOWN, LOOK_AT, CPM);
    const uint32_t before = grid_hash(&fixture->out.fine);
    grass->sway_rect.ix0 += 200; /* now its west edge is under the picture */
    grass->sway_rect.ix1 += 200;
    grass->sway_rect.iy0 += 130;
    grass->sway_rect.iy1 += 130;
    draw(fixture, VIEW_TOPDOWN, LOOK_AT, CPM);
    CHECK(grid_hash(&fixture->out.fine) == before);
}

/* the side view's rows */
TEST_F(Stage, side_row_thins_out_gently_as_she_passes_it) {
    plant_row(fixture, FLAT_ROW, 40); /* 40 cm: never a ghost */
    const float row_y = ground_cell_centre((GroundCell){ 0, FLAT_ROW }).y;
    int32_t ink[4];
    static const float BEHIND_HER_M[] = { 0.05f, -0.05f, -0.5f, -1.5f };
    for (int32_t i = 0; i < 4; i++) {
        draw(fixture, VIEW_SIDE, (Vec3){ FLAT_M.x, row_y - BEHIND_HER_M[i], 0 }, CPM);
        ink[i] = ink_count(&fixture->out.fine);
    }
    CHECK_REL(ink[1], ink[0], 0.15);
    CHECK_REL(ink[2], ink[0] * 0.62, 0.25);
    CHECK_REL(ink[3], ink[0] * 0.24, 0.35);
}

TEST_F(Stage, side_rows_get_fewer_and_darker_with_the_distance_and_end_8_m_behind_her) {
    plant_everywhere(fixture, 60);
    draw(fixture, VIEW_SIDE, FLAT_M, CPM);
    const Grid *fine = &fixture->out.fine;
    int32_t beyond_4_m = 0, beyond_9_m = 0, brightest_near = 0, brightest_far = 0;
    for (int32_t i = 0; i < fine->cols * fine->rows; i++) {
        const float behind_m = fine->depth_m[i] - FLAT_M.y;
        if (fine->cells[i].glyph == GLYPH_NONE) {
            continue;
        }
        const int32_t green = fine->cells[i].g;
        beyond_4_m += behind_m > 4;
        beyond_9_m += behind_m > 9;
        brightest_near = behind_m < 0.5f && green > brightest_near ? green : brightest_near;
        brightest_far = behind_m > 4 && green > brightest_far ? green : brightest_far;
    }
    CHECK(beyond_4_m > 10);
    CHECK_INT(beyond_9_m, 0);
    CHECK(brightest_far * 2 < brightest_near);
}

/* every other cell, the same ones wherever the ghost is */
TEST_F(Stage, ghosts_are_dim_and_leave_out_every_other_cell) {
    plant_everywhere(fixture, 90);
    draw(fixture, VIEW_SIDE, LOOK_AT, CPM);
    const Grid *fine = &fixture->out.fine;
    int32_t kept = 0, left_out = 0, brightest = 0, brightest_ghost = 0;
    for (int32_t i = 0; i < fine->cols * fine->rows; i++) {
        const CellPos at = { i % fine->cols, i / fine->cols };
        kept += (fine->flags[i] & CELL_GHOST) != 0 && view_ghost_keeps(at);
        left_out += (fine->flags[i] & CELL_GHOST) != 0 && !view_ghost_keeps(at);
        const int32_t green = fine->cells[i].g;
        if (fine->flags[i] & CELL_GHOST) {
            brightest_ghost = green > brightest_ghost ? green : brightest_ghost;
        }
        brightest = green > brightest ? green : brightest;
    }
    CHECK(kept > 50);
    CHECK_INT(left_out, 0);
    CHECK(brightest_ghost * 2 < brightest); /* GHOST_BRIGHTNESS is 0.35 */
}

/* the slab ends 3 m in front of her, in the middle of a row of tufts: its nearer blades are out */
TEST_F(Stage, side_view_ends_where_its_slab_does) {
    const float her_y = ground_cell_centre((GroundCell){ 0, FLAT_ROW }).y + SLAB_NEAR_M;
    int32_t feet = 0, too_near = 0;
    plant_row(fixture, FLAT_ROW, 40);
    draw(fixture, VIEW_SIDE, (Vec3){ FLAT_M.x, her_y, 0 }, CPM);
    const Grid *fine = &fixture->out.fine;
    for (int32_t i = fine->cols * fine->rows - 1; i >= 0 && feet < 5; i--) {
        if (fine->cells[i].glyph != GLYPH_NONE) { /* from the bottom: the feet come first */
            feet++;
            too_near += fine->depth_m[i] < her_y - SLAB_NEAR_M - 0.02f;
        }
    }
    CHECK_INT(feet, 5);
    CHECK_INT(too_near, 0);
}

/* A tuft in front of her stands on the line of the cut, though its own ground, which is not drawn,
 * is higher (the second one) or lower; one behind it on its own. The lowest cell that the tuft adds
 * to the picture is on the true ground there, within a figure cell. */
TEST_F(Stage, side_blades_stand_on_the_ground_that_is_drawn) {
    static const struct {
        GroundCell tuft;
        float behind_her_m;
    } CASES[] = { { { 66, 61 }, 0.1f }, { { 66, 69 }, -0.9f }, { { 66, 57 }, -0.9f } };
    ViewOut bare;
    REQUIRE(view_out_init(&bare, SCREEN_COLS, SCREEN_ROWS));
    for (int32_t i = 0; i < 3; i++) {
        const Vec2 foot = ground_cell_centre(CASES[i].tuft);
        const float her_y = foot.y - CASES[i].behind_her_m;
        const Vec3 focus = { LOOK_AT.x, her_y, 0 };
        draw_picture(&fixture->sim, VIEW_SIDE, focus, CPM, &bare);
        plant(fixture, CASES[i].tuft, FULL_COVER, 30);
        draw_picture(&fixture->sim, VIEW_SIDE, focus, CPM, &fixture->out);
        const ViewFrame frame = look(fixture, VIEW_SIDE, focus, CPM);
        draw_picture(&fixture->sim, VIEW_SIDE, focus, CPM, &fixture->out);
        const Grid *fine = &fixture->out.fine;
        int32_t lowest = 0, col = 0;
        for (int32_t k = 0; k < fine->cols * fine->rows; k++) {
            if (fine->cells[k].glyph != bare.fine.cells[k].glyph) {
                lowest = k / fine->cols;
                col = k % fine->cols;
            }
        }
        const float x = frame.origin.x + ((float)col + 0.5f) / FINE_SCALE * frame.m_per_col;
        const float ground_m = terrain_height(&fixture->sim.terrain, x, fmaxf(foot.y, her_y));
        const float true_row = view_project(&frame, (Vec3){ x, her_y, ground_m }).row * FINE_SCALE;
        CHECK_NEAR((float)lowest + 0.5f, true_row, 1.0);
        plant(fixture, CASES[i].tuft, 0, 0);
    }
    view_out_free(&bare);
}
