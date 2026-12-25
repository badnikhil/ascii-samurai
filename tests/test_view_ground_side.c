#include <math.h>
#include <stddef.h>

#include "check.h"

#include "view.h"
#include "view_ground_fixture.h"
#include "view_grounds.h"

static Rgbf paper_at_depth(const Sim *sim, float her_y, float depth_m, ViewOut *out);

/* side view: from the first land in a column down to the bottom row there is no gap, neither in
 * the cross-section nor between it and the land that rises further back */
TEST(side_ground_is_solid_down_to_the_bottom_row) {
    static const Vec3 SPOTS[] = { { HILL_X_M, HILL_Y_M - 20, 0 },
                                  { HILL_X_M + 5, HILL_Y_M - 6, 0 },
                                  { 126.5f, 1, 0 } };
    static Sim w;
    ground_hill(&w);
    ViewOut out;
    REQUIRE(view_out_init(&out, SCREEN_COLS, SCREEN_ROWS));
    for (int32_t i = 0; i < ZOOM_STEPS * (int32_t)(sizeof SPOTS / sizeof SPOTS[0]); i++) {
        Vec3 spot = SPOTS[i / ZOOM_STEPS];
        spot.z = terrain_height(&w.terrain, spot.x, spot.y);
        Camera camera = { spot, spot, ZOOM_CPM[i % ZOOM_STEPS] };
        ViewScene scene = { &w, &camera, 1.0f, spot, 0 };
        view_draw(VIEW_SIDE, &scene, &out);
        const Cell *cells = out.world.cells;
        int32_t gaps = 0, last_row = (out.world.rows - 1) * out.world.cols;
        for (int32_t cell = 0; cell < last_row; cell++) {
            gaps +=
                cells[cell].glyph != GLYPH_NONE && cells[cell + out.world.cols].glyph == GLYPH_NONE;
        }
        for (int32_t col = 0; col < out.world.cols; col++) {
            gaps += cells[last_row + col].glyph == GLYPH_NONE;
        }
        /* side: the ground is solid down to the bottom row */
        CHECK_INT(gaps, 0);
    }
    view_out_free(&out);
}

/* The line of the cut lies on the true ground, not on the edge of the cell it falls in: at most
 * half a row of the figure grid beside it, so whoever stands at the true height stands on the line.
 * On slopes both ways, at heights that fall anywhere in a cell, at rest and while the zoom glides.
 */
TEST(side_ground_line_lies_on_the_true_ground) {
    static Sim ground;
    ViewOut out;
    REQUIRE(view_out_init(&out, 80, 40));
    static const float SLOPES[] = { 0, 0.25f, 0.5f, -0.5f };
    float worst_rows = 0;
    int32_t without_line = 0, without_earth = 0;
    for (int32_t i = 0; i < 4 * 9; i++) {
        const float height_m = 10 + 0.031f * (float)i, glide = i % 3 == 0 ? 1 : 1.37f;
        ground_plane(&ground, SLOPES[i % 4], 40, height_m);
        const Vec3 at = { 40, 40, height_m };
        const Camera camera = { at, at, 8 * glide }, after_zoom = { at, at, 8 };
        const ViewScene scene = { &ground, &camera, 1, at, 0 };
        const ViewFrame f = view_frame_gliding(VIEW_SIDE, &scene, &after_zoom, &out.world);
        view_draw_gliding(VIEW_SIDE, &scene, &after_zoom, &out);
        const Grid *fine = &out.fine;
        for (int32_t col = 0; col < fine->cols; col++) {
            const float x = f.origin.x + ((float)col + 0.5f) / FINE_SCALE * f.m_per_col;
            const float true_row =
                view_project(&f, (Vec3){ x, 40, terrain_height(&ground.terrain, x, 40) }).row;
            int32_t line = fine->rows - 1; /* the lowest cell with ink */
            while (line >= 0 && (fine->cells[col + line * fine->cols].glyph == GLYPH_NONE ||
                                 fine->cells[col + line * fine->cols].glyph == GLYPH_PAPER)) {
                line--;
            }
            const float drawn_row = (float)(line + 1) / FINE_SCALE;
            const int32_t under = col + (line + 1) * fine->cols;
            const int32_t world = col / FINE_SCALE + (line + 1) / FINE_SCALE * out.world.cols;
            without_line += line < 0;
            without_earth += !((fine->flags[under] | out.world.flags[world]) & CELL_PAPER);
            worst_rows = fmaxf(worst_rows, fabsf(drawn_row - true_row));
        }
    }
    CHECK_INT(without_line, 0);
    CHECK_INT(without_earth, 0);
    CHECK(worst_rows <= 0.5f / FINE_SCALE + 1e-3f);
    view_out_free(&out);
}

/* the ground rises a metre per metre to the north and is 2 m high at y = 62: a cut taken in
 * front of the focus or behind it would put the surface line 4 rows off */
TEST(side_section_is_cut_at_the_focus) {
    static Sim ground;
    ground_cliff(&ground, 60, 1);
    ViewOut out;
    REQUIRE(view_out_init(&out, 40, 20));
    draw_side(&ground, (Vec3){ 20, 62, 2 }, 8, &out);
    /* 2 m lie on the upper edge of world row 15, so the line is in the figure row above */
    const int32_t line = 40 + (15 * FINE_SCALE - 1) * out.fine.cols;
    CHECK_INT(out.fine.cells[line].glyph, '_' - GLYPH_FIRST);
    CHECK_NEAR(out.fine.depth_m[line], 62 + DEPTH_EPSILON_M, 1e-4);
    CHECK_NEAR(out.world.depth_m[20 + 15 * out.world.cols], 62, 0);
    CHECK(out.world.flags[20 + 14 * out.world.cols] & CELL_SOLID); /* the slope behind the line */
    CHECK(out.world.depth_m[20 + 14 * out.world.cols] > 62);
    view_out_free(&out);
}

TEST(side_surface_line_of_level_ground_has_the_sky_behind_it) {
    ViewOut out;
    REQUIRE(view_out_init(&out, 40, 20));
    draw_side(level_ground(), (Vec3){ 20, 62, 0 }, 8, &out);
    const int32_t line = 40 + (15 * FINE_SCALE - 1) * out.fine.cols;
    CHECK_INT(out.fine.cells[line].glyph, '_' - GLYPH_FIRST);
    CHECK_INT(out.fine.flags[line], 0);
    CHECK_INT(out.world.flags[20 + 14 * out.world.cols], 0);
    CHECK_INT(out.world.cells[20 + 14 * out.world.cols].glyph, GLYPH_NONE);
    CHECK(out.world.flags[20 + 15 * out.world.cols] & CELL_SOLID);
    view_out_free(&out);
}

/* A steep step 25 m behind the focus: 1/e of its own colour is left, the rest is the air's, which
 * is as bright as the sky. The turf is { 0.0042, 0.0062, 0.0024 }, the air { 0.0115, 0.0150, 0.0200
 * }, and
 * a face as steep as this has a tone of 1.06. 5 m behind the focus it still is green. */
TEST(side_land_behind_turns_pale_and_blue_with_distance) {
    static Sim ground;
    ground_cliff(&ground, 64, 0.55f);
    ViewOut out;
    REQUIRE(view_out_init(&out, 40, 20));
    const Rgbf far = paper_at_depth(&ground, 40, 65, &out);
    CHECK_REL(far.r, 0.0088 * 1.06, 0.12);
    CHECK_REL(far.g, 0.0118 * 1.06, 0.12);
    CHECK_REL(far.b, 0.0135 * 1.06, 0.12);
    const Rgbf near = paper_at_depth(&ground, 60, 65, &out);
    CHECK(near.g > 1.2f * near.b);
    view_out_free(&out);
}

/* She walks north past a row of posts: the land behind gets nearer by a metre in the reckoning, but
 * its cells change one by one, not all in that frame. */
TEST(side_land_behind_changes_its_colour_cell_by_cell) {
    static Sim ground;
    ground_cliff(&ground, 60, 0.5f);
    ViewOut out;
    REQUIRE(view_out_init(&out, 160, 40));
    float before = 0, least = 1e9f, most = 0;
    for (int32_t step = 0; step <= 40; step++) {
        const float y = 49.5f + 0.05f * (float)step; /* two whole metres */
        draw_side(&ground, (Vec3){ 60, y, 0 }, 8, &out);
        float light = 0;
        for (int32_t i = 0; i < out.world.cols * out.world.rows; i++) {
            light += out.world.depth_m[i] > y + 1 && out.world.depth_m[i] < 65
                         ? paper_of(&out.world, i).b
                         : 0;
        }
        if (step > 0) {
            const float change = before - light;
            least = fminf(least, change);
            most = fmaxf(most, change);
        }
        before = light;
    }
    CHECK(most > 0);
    CHECK(most < before * 0.012f); /* a fifteenth of the way from 10 m to 9 m would be 0.002 */
    CHECK(least > -before * 0.004f);
    view_out_free(&out);
}

/* Two banks across the view, the farther one higher: a line runs along the edge of the nearer one,
 * and between the banks nothing is drawn. */
TEST(side_nearer_ridge_has_a_line_before_the_land_behind_it) {
    static Sim ground;
    ground_level(&ground, 0);
    Terrain *t = &ground.terrain;
    for (int32_t i = 0; i < t->posts_x * t->posts_y; i++) {
        const int32_t y = i / t->posts_x;
        t->height[i] = y == 50 ? 1 : y >= 60 ? 2 : 0;
    }
    terrain_update_height_bounds(t);
    ViewOut out;
    REQUIRE(view_out_init(&out, 40, 40));
    draw_side(&ground, (Vec3){ 20, 45.5f, 0 }, 16, &out);
    const int32_t zero_row = floor_to_i32(0.72f * 41) * FINE_SCALE;
    const Grid *fine = &out.fine;
    for (int32_t col = 0; col < fine->cols; col++) {
        const int32_t near = col + (zero_row - 1 * 8 * FINE_SCALE - 1) * fine->cols;
        const int32_t far = col + (zero_row - 2 * 8 * FINE_SCALE - 1) * fine->cols;
        CHECK_INT(fine->cells[near].glyph, '_' - GLYPH_FIRST);
        CHECK_NEAR(fine->depth_m[near], 50 + DEPTH_EPSILON_M, 1e-3);
        CHECK_INT(fine->cells[far].glyph, '_' - GLYPH_FIRST);
        CHECK_NEAR(fine->depth_m[far], 60 + DEPTH_EPSILON_M, 1e-3);
    }
    view_out_free(&out);
}

/* The cut of level ground at 16 cells per metre: brown soil that darkens downwards, and grey rock
 * under it; more than one kind of mark in it, so it is no flat block. */
TEST(side_cut_shows_soil_over_rock_and_gets_darker_downwards) {
    ViewOut out;
    REQUIRE(view_out_init(&out, SCREEN_COLS, SCREEN_ROWS));
    draw_side(level_ground(), (Vec3){ 40, 62, 0 }, 16, &out);
    const Grid *g = &out.world;
    const int32_t surface = 65; /* 0.72 of 91 rows, 12.5 cm each */
    CHECK_INT(g->flags[(surface - 1) * g->cols], 0);
    const CellPos size = { g->cols, 2 };
    const Rgbf soil = mean_paper(g, (CellPos){ 0, surface + 5 }, size);
    const Rgbf rock = mean_paper(g, (CellPos){ 0, g->rows - 2 }, size);
    CHECK(soil.r > 1.5f * soil.b);
    CHECK_REL(rock.r, rock.b, 0.15);
    CHECK(rgbf_luminance(rock) < 0.5f * rgbf_luminance(soil));
    int32_t marks = 0;
    for (int32_t i = (surface + 1) * g->cols; i < g->rows * g->cols; i++) {
        marks += g->cells[i].glyph != GLYPH_PAPER;
    }
    CHECK(marks > g->cols && marks < g->cols * (g->rows - surface) / 2);
    view_out_free(&out);
}

/* the mean paper of what is drawn at one depth, with her at (20, her_y) */
static Rgbf paper_at_depth(const Sim *sim, float her_y, float depth_m, ViewOut *out) {
    draw_side(sim, (Vec3){ 20, her_y, 0 }, 8, out);
    Rgbf sum = { 0, 0, 0 };
    float cells = 0;
    for (int32_t i = 0; i < out->world.cols * out->world.rows; i++) {
        if (out->world.depth_m[i] == depth_m) {
            sum = rgbf_add(sum, paper_of(&out->world, i));
            cells++;
        }
    }
    CHECK(cells > 0);
    return rgbf_scaled(sum, 1 / cells);
}
