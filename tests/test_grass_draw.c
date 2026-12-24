#include "check.h"

#include <math.h>
#include <stdlib.h>

#include "grass_blade.h"
#include "grass_draw.h"
#include "grass_fixture.h"
#include "grass_sow.h"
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
static const GroundCell TUFTS_FROM = { 20, 23 };
#define FLAT_ROW 24 /* of ground cells, at 6.1 m */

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
static void plant_row(Stage *stage, int32_t iy, uint8_t length_cm);
static void plant_everywhere(Stage *stage, uint8_t length_cm);
static ViewFrame look(Stage *stage, ViewKind view, Vec3 look_at, float cpm);
static void draw(Stage *stage, ViewKind view, Vec3 look_at, float cpm);
static void draw_picture(const Sim *sim, ViewKind view, Vec3 focus, float cpm, ViewOut *out);
static Vec3 foot_of(const Stage *stage, const GrassBlade *blade);
static FinePos fine_cell(const ViewFrame *frame, Vec3 p);
static void check_blade_from_foot_to_tip(Stage *stage, ViewKind view, Vec2 sway);
static int32_t inked_in_col(const Grid *fine, int32_t col);
static int32_t inked_in_row(const Grid *fine, int32_t row);
static int32_t count_glyph(const Grid *grid, uint8_t glyph);
static int32_t ink_count(const Grid *grid);
static double mean_green(const Grid *grid);
static int32_t cells_not_moved_by(const Grid *before, const Grid *after, CellPos moved);
static int32_t shade_not_moved_by(const Grid *before, const Grid *after, CellPos moved);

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
    draw_picture(&fixture->sim, VIEW_TOPDOWN, LOOK_AT, CPM, &fixture->out);
    const double bare = mean_green(&fixture->out.world);
    plant_everywhere(fixture, 60);
    draw_picture(&fixture->sim, VIEW_TOPDOWN, LOOK_AT, CPM, &fixture->out);
    CHECK(count_glyph(&fixture->out.fine, GLYPH_STROKE_BAR) > 100);
    CHECK(mean_green(&fixture->out.world) < 0.5 * bare);
    draw_picture(&fixture->sim, VIEW_SIDE, LOOK_AT, CPM, &fixture->out);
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

/* what makes a gust show from far away; more so from the side, where little grass is seen */
TEST_F(Stage, bent_grass_catches_more_light_than_upright_grass) {
    static const struct {
        ViewKind view;
        double least, most; /* times as bright */
    } CASES[] = { { VIEW_TOPDOWN, 1.2, 1.8 }, { VIEW_SIDE, 1.7, 2.6 } };
    plant_everywhere(fixture, 60);
    for (int32_t i = 0; i < 2; i++) {
        grass_pluck(&fixture->sim.grass, (Vec2){ 0, 0 });
        draw(fixture, CASES[i].view, LOOK_AT, CPM);
        const double upright = mean_green(&fixture->out.fine);
        grass_pluck(&fixture->sim.grass, (Vec2){ 1, 0 });
        draw(fixture, CASES[i].view, LOOK_AT, CPM);
        const double times = mean_green(&fixture->out.fine) / upright;
        CHECK_NEAR(times, (CASES[i].least + CASES[i].most) / 2,
                   (CASES[i].most - CASES[i].least) / 2);
    }
}

/* the brightest there is: one part of a colour that ran over 255 would turn a blade magenta */
TEST_F(Stage, grass_stays_green_however_it_lies) {
    static const ViewKind VIEWS[] = { VIEW_TOPDOWN, VIEW_SIDE };
    static const float LEANS[] = { 0, 1, GRASS_MAX_LEAN_RAD };
    plant_everywhere(fixture, 60);
    for (int32_t i = 0; i < 6; i++) {
        grass_pluck(&fixture->sim.grass, (Vec2){ LEANS[i % 3], 0 });
        draw(fixture, VIEWS[i / 3], LOOK_AT, CPM);
        const Grid *fine = &fixture->out.fine;
        int32_t not_green = 0;
        for (int32_t k = 0; k < fine->cols * fine->rows; k++) {
            const Cell c = fine->cells[k];
            not_green += c.glyph != GLYPH_NONE && (c.g <= c.r || c.g <= c.b);
        }
        CHECK_INT(not_green, 0);
    }
}

/* on both lines of a cell, or the meadow would look ruled */
TEST_F(Stage, grass_pressed_to_the_ground_is_drawn_flat) {
    plant_everywhere(fixture, 60);
    grass_pluck(&fixture->sim.grass, (Vec2){ GRASS_MAX_LEAN_RAD, 0 });
    draw(fixture, VIEW_SIDE, LOOK_AT, CPM);
    const int32_t low = count_glyph(&fixture->out.fine, '_' - GLYPH_FIRST);
    const int32_t middle = count_glyph(&fixture->out.fine, GLYPH_BOX_H);
    CHECK(low + middle > ink_count(&fixture->out.fine) * 7 / 10);
    CHECK(low > ink_count(&fixture->out.fine) / 10 && middle > low);
}

/* She walks a world cell east or north over the hill and the camera goes with her: every cell of
 * the picture, blades and shade, is found again one world cell further on, up to the picture's
 * edges. No blade depends on where she or the camera is. */
TEST_F(Stage, meadow_stays_where_it_is_when_she_walks) {
    static const float ZOOMS[] = { 8, 16, 32 };
    ViewOut after;
    REQUIRE(view_out_init(&after, SCREEN_COLS, SCREEN_ROWS));
    grass_sow(&fixture->sim.grass, sim_land(&fixture->sim));
    for (int32_t i = 0; i < 6; i++) {
        const float cpm = ZOOMS[i / 2], cell_east_m = 1 / cpm, cell_north_m = CELL_ASPECT / cpm;
        const bool is_north = i % 2 == 1;
        const Vec3 there = { LOOK_AT.x + (is_north ? 0 : cell_east_m),
                             LOOK_AT.y + (is_north ? cell_north_m : 0), 0 };
        draw_picture(&fixture->sim, VIEW_TOPDOWN, LOOK_AT, cpm, &fixture->out);
        draw_picture(&fixture->sim, VIEW_TOPDOWN, there, cpm, &after);
        const CellPos moved = { is_north ? 0 : -1, is_north ? 1 : 0 };
        const CellPos fine = { moved.col * FINE_SCALE, moved.row * FINE_SCALE };
        CHECK(ink_count(&after.fine) > 1000);
        CHECK_INT(shade_not_moved_by(&fixture->out.world, &after.world, moved), 0);
        CHECK_INT(cells_not_moved_by(&fixture->out.fine, &after.fine, fine), 0);
    }
    view_out_free(&after);
}

/* tall grass south of her is nearer to the camera, but only the side view makes ghosts of it */
TEST_F(Stage, all_grass_from_above_is_drawn_alike_whatever_side_of_her_it_is) {
    plant_everywhere(fixture, 90);
    draw(fixture, VIEW_TOPDOWN, LOOK_AT, CPM);
    const Grid *fine = &fixture->out.fine;
    int32_t flagged = 0, ink[2] = { 0, 0 };
    float light[2] = { 0, 0 };
    for (int32_t i = 0; i < fine->cols * fine->rows; i++) {
        const int32_t is_south = i / fine->cols >= fine->rows / 2;
        flagged += fine->flags[i] != 0;
        ink[is_south] += fine->cells[i].glyph != GLYPH_NONE;
        light[is_south] += (float)fine->cells[i].g;
    }
    CHECK_INT(flagged, 0);
    CHECK_REL(ink[1], ink[0], 0.1);
    CHECK_REL(light[1], light[0], 0.1);
}

/* 40 tufts that each show half a blade on average: about every other one shows one, in no order */
TEST_F(Stage, tufts_of_the_same_cover_differ_in_how_many_blades_they_show) {
    int32_t shown = 0, changes = 0;
    bool was_shown = false;
    const ViewFrame frame = look(fixture, VIEW_TOPDOWN, FLAT_M, CPM);
    for (int32_t i = 0; i < 40; i++) {
        const GroundCell cell = { TUFTS_FROM.ix + i, TUFTS_FROM.iy };
        plant(fixture, cell, ONE_BLADE_COVER / 2, 60);
        look(fixture, VIEW_TOPDOWN, FLAT_M, CPM);
        grass_draw_topdown(&fixture->sim.grass, &fixture->sim.terrain, &frame, &fixture->out);
        const bool is_shown = ink_count(&fixture->out.fine) > 0;
        shown += is_shown;
        changes += i > 0 && is_shown != was_shown;
        was_shown = is_shown;
        plant(fixture, cell, 0, 0);
    }
    CHECK_NEAR(shown, 20, 9);
    CHECK_NEAR(changes, 20, 9);
}

TEST_F(Stage, blade_is_dark_at_the_foot_and_bright_at_the_tip) {
    plant(fixture, TUFT, ONE_BLADE_COVER, 90);
    draw(fixture, VIEW_TOPDOWN, LOOK_AT, CPM);
    const Grid *fine = &fixture->out.fine;
    int32_t tip = 0, foot = 0;
    for (int32_t i = 0; i < fine->cols * fine->rows; i++) {
        if (fine->cells[i].glyph != GLYPH_NONE) {
            tip = tip ? tip : fine->cells[i].g; /* the topmost */
            foot = fine->cells[i].g;
        }
    }
    CHECK(tip > 0);
    CHECK_REL(foot, tip * 0.5, 0.15);
}

/* it leans into the picture from beyond the edge */
TEST_F(Stage, blade_with_its_foot_outside_the_picture_shows_its_tip) {
    static const float SIDES[] = { 1, -1 }; /* the tuft is east of the picture, then west */
    const Vec2 foot = ground_cell_centre(TUFT);
    plant(fixture, TUFT, FULL_COVER, 90);
    for (int32_t i = 0; i < 2; i++) {
        const float to_middle_m = ((float)SCREEN_COLS / 2 / CPM + 0.4f) * SIDES[i];
        const Vec3 look_at = { foot.x - to_middle_m, foot.y - 0.5f, 0 };
        grass_pluck(&fixture->sim.grass, (Vec2){ 0, 0 });
        draw(fixture, VIEW_TOPDOWN, look_at, CPM);
        CHECK_INT(ink_count(&fixture->out.fine), 0);
        grass_pluck(&fixture->sim.grass, (Vec2){ -1.2f * SIDES[i], 0 });
        draw(fixture, VIEW_TOPDOWN, look_at, CPM);
        CHECK(ink_count(&fixture->out.fine) > 5);
    }
}

/* drawn in any order: something that stands in front of the tuft already stays in front */
TEST_F(Stage, blades_go_behind_what_is_nearer) {
    const FlaggedCell wall = { cell_of('#', (Rgb){ 200, 0, 0 }), CELL_SOLID };
    Grid *fine = &fixture->out.fine;
    const ViewFrame frame = look(fixture, VIEW_TOPDOWN, LOOK_AT, CPM);
    for (int32_t i = 0; i < fine->cols * fine->rows; i++) {
        grid_put_flagged(fine, (CellPos){ i % fine->cols, i / fine->cols }, 0, wall);
    }
    plant_everywhere(fixture, 60);
    grass_draw_topdown(&fixture->sim.grass, &fixture->sim.terrain, &frame, &fixture->out);
    CHECK_INT(count_glyph(fine, '#' - GLYPH_FIRST), fine->cols * fine->rows);
}

/* Zoomed out by two there are four times as many tufts from above and twice as many in a row, and
 * blades half as long. All drawn, that would be twice and once the ink; the gaps stay open. */
TEST_F(Stage, wide_picture_of_a_meadow_is_not_denser_than_the_usual_one) {
    const Grid *fine = &fixture->out.fine;
    plant_row(fixture, FLAT_ROW, 60);
    const Vec3 her = { FLAT_M.x, (float)FLAT_ROW * GROUND_CELL_M, 0 };
    draw(fixture, VIEW_SIDE, her, CPM);
    const int32_t usual_row = ink_count(fine);
    draw(fixture, VIEW_SIDE, her, CPM / 2);
    CHECK_REL(ink_count(fine), usual_row * 0.55, 0.2);
    plant_everywhere(fixture, 60);
    draw(fixture, VIEW_TOPDOWN, FLAT_M, CPM);
    const int32_t usual = ink_count(fine);
    draw(fixture, VIEW_TOPDOWN, FLAT_M, CPM / 2);
    CHECK_REL(ink_count(fine), usual * 0.72, 0.1);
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
}

/* the soil in the shade */

TEST_F(Stage, ground_is_darkest_under_the_thickest_grass_and_keeps_its_depth) {
    const ViewFrame frame = look(fixture, VIEW_TOPDOWN, LOOK_AT, CPM);
    Grid *world = &fixture->out.world;
    for (int32_t i = 0; i < world->cols * world->rows; i++) {
        const float row = (float)(i / world->cols) + 0.5f;
        world->cells[i] = cell_of('.', (Rgb){ 100, 90, 80 });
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
    CHECK_INT(under_full.glyph, '.' - GLYPH_FIRST);
    CHECK_NEAR(under_full.r, 100 * 0.2, 1);
    CHECK_NEAR(under_full.g, 90 * 0.2, 1);
    CHECK_NEAR(under_full.b, 80 * 0.2, 1);
    CHECK_NEAR(under_thin.g, 90 * (1 - 0.8 * 80 / 255), 1);
    CHECK_INT(world->cells[row_start + floor_to_i32(bare.col)].g, 90);
    CHECK_NEAR(world->depth_m[row_start + floor_to_i32(full.col)],
               frame.origin.y - (floorf(full.row) + 0.5f) / frame.rpm, 0);
}

/* or there would be a line where the shade begins */
TEST_F(Stage, faintest_shade_is_the_colour_of_the_ground) {
    const ViewFrame frame = look(fixture, VIEW_TOPDOWN, LOOK_AT, CPM);
    Grid *world = &fixture->out.world;
    for (int32_t i = 0; i < world->cols * world->rows; i++) {
        world->depth_m[i] = LOOK_AT.y;
        world->cells[i] = cell_of('.', (Rgb){ 200, 150, 100 });
    }
    for (int32_t i = 0; i < fixture->sim.ground.cols * fixture->sim.ground.rows; i++) {
        fixture->sim.grass.cover[i] = 1;
    }
    grass_shade_ground(&fixture->sim.grass, &frame, world);
    const Cell faint = world->cells[world->cols * (world->rows / 2) + world->cols / 2];
    CHECK_NEAR(faint.r, 200, 1);
    CHECK_NEAR(faint.g, 150, 1);
    CHECK_NEAR(faint.b, 100, 1);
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

static void plant_row(Stage *stage, int32_t iy, uint8_t length_cm) {
    const GroundRect all = ground_bounds(&stage->sim.ground);
    for (int32_t ix = all.ix0; ix < all.ix1; ix++) {
        plant(stage, (GroundCell){ ix, iy }, FULL_COVER, length_cm);
    }
}

static void plant_everywhere(Stage *stage, uint8_t length_cm) {
    const GroundRect all = ground_bounds(&stage->sim.ground);
    for (int32_t iy = all.iy0; iy < all.iy1; iy++) {
        plant_row(stage, iy, length_cm);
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

/* the whole picture, with her at the middle of it */
static void draw_picture(const Sim *sim, ViewKind view, Vec3 focus, float cpm, ViewOut *out) {
    const Camera camera = { focus, focus, cpm };
    const ViewScene scene = { sim, &camera, 1.0f, focus, 0 };
    view_draw(view, &scene, out);
}

static Vec3 foot_of(const Stage *stage, const GrassBlade *blade) {
    const Vec2 at = blade->foot_m;
    return (Vec3){ at.x, at.y, terrain_height(&stage->sim.terrain, at.x, at.y) };
}

static FinePos fine_cell(const ViewFrame *frame, Vec3 p) {
    const ScreenPos s = view_project(frame, p);
    return (FinePos){ floor_to_i32(s.col * FINE_SCALE), floor_to_i32(s.row * FINE_SCALE) };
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

/* of the cells that both pictures show: those of `before` that `after` does not have `moved` cells
 * further on */
static int32_t cells_not_moved_by(const Grid *before, const Grid *after, CellPos moved) {
    int32_t differing = 0;
    for (int32_t i = 0; i < before->cols * before->rows; i++) {
        const CellPos there = { i % before->cols + moved.col, i / before->cols + moved.row };
        if (grid_contains(after, there)) {
            const Cell a = before->cells[i], b = after->cells[there.col + there.row * after->cols];
            differing += a.glyph != b.glyph || a.r != b.r || a.g != b.g || a.b != b.b;
        }
    }
    return differing;
}

/* The same for the ground under the grass. A step of the shade is allowed: where the picture cuts a
 * pair of cells in two, the other half is measured. The glyphs that the blades cover are gone. */
static int32_t shade_not_moved_by(const Grid *before, const Grid *after, CellPos moved) {
    int32_t differing = 0;
    for (int32_t i = 0; i < before->cols * before->rows; i++) {
        const CellPos there = { i % before->cols + moved.col, i / before->cols + moved.row };
        if (grid_contains(after, there)) {
            const int32_t j = there.col + there.row * after->cols;
            const Cell a = before->cells[i], b = after->cells[j];
            const bool is_same_glyph =
                a.glyph == b.glyph || a.glyph == GLYPH_PAPER || b.glyph == GLYPH_PAPER;
            differing +=
                !is_same_glyph || abs(a.g - b.g) > 1 || before->flags[i] != after->flags[j];
        }
    }
    return differing;
}

/* of the inked cells */
static double mean_green(const Grid *grid) {
    double sum = 0;
    for (int32_t i = 0; i < grid->cols * grid->rows; i++) {
        sum += grid->cells[i].glyph != GLYPH_NONE ? grid->cells[i].g : 0;
    }
    return sum / ink_count(grid);
}
