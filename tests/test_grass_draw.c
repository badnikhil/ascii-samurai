#include <math.h>
#include <stdlib.h>

#include "check.h"

#include "grass_draw.h"
#include "grass_draw_fixture.h"
#include "grass_fixture.h"
#include "grass_sow.h"
#include "sim.h"
#include "view.h"

static const GroundCell TUFTS_FROM = { 20, 23 };

static int32_t cells_not_moved_by(const Grid *before, const Grid *after, CellPos moved);
static int32_t shade_not_moved_by(const Grid *before, const Grid *after, CellPos moved);
static double mean_green(const Grid *grid);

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
