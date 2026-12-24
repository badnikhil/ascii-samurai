/* the ground passes of both views: no holes, the right metre in each cell, true depth */
#include "check.h"

#include <math.h>
#include <stddef.h>
#include <string.h>

#include "view.h"
#include "view_grounds.h"
#include "view_topdown.h"

#define SCREEN_COLS 320
#define SCREEN_ROWS 90
#define ZOOM_STEPS 3
#define MARCH_STEPS_PER_ROW 16      /* the reference march samples the ground this finely */
#define MARCH_MARGIN_M 3.0f         /* taller than the hill: how far beyond the screen it starts */
#define MARCH_DEPTH_SLACK_ROWS 4.0f /* a drawn cell may be this many rows of ground farther */
#define SURFACE_TOLERANCE_ROWS 2.0f
#define PLATEAU_HEIGHT_M 0.5f /* lifts the ground 1.4 rows at 8 cells per metre */

static const float ZOOM_CPM[ZOOM_STEPS] = { 8, 16, 32 };

static ViewFrame draw_topdown(const Sim *sim, Vec3 look_at, float cpm, ViewOut *out);
static void draw_side(const Sim *sim, Vec3 look_at, float cpm, ViewOut *out);
static float middle_light(const Sim *sim, Vec3 look_at, ViewOut *out);
static Rgbf paper_at_depth(const Sim *sim, float her_y, float depth_m, ViewOut *out);
static int32_t cells_that_differ(const Grid *a, const Grid *b);
static int32_t count_holes(const Grid *g);
static int32_t count_cells_off_the_march(const Sim *sim, const ViewFrame *f, const Grid *g);

/* every cell of the grid shows ground: on the hill, beside it, on flat ground and at the
 * world's corners, at every zoom */
TEST(topdown_ground_has_no_holes) {
    static const Vec3 SPOTS[] = { { HILL_X_M, HILL_Y_M - 6, 0 },
                                  { HILL_X_M, HILL_Y_M, 0 },
                                  { HILL_X_M + 5, HILL_Y_M + 6, 0 },
                                  { 20, 20, 0 },
                                  { 1, 1, 0 },
                                  { 126.5f, 126.5f, 0 } };
    static Sim w;
    ground_hill(&w);
    ViewOut out;
    REQUIRE(view_out_init(&out, SCREEN_COLS, SCREEN_ROWS));
    for (int32_t zoom = 0; zoom < ZOOM_STEPS; zoom++) {
        int32_t holes = 0;
        for (size_t spot = 0; spot < sizeof SPOTS / sizeof SPOTS[0]; spot++) {
            draw_topdown(&w, SPOTS[spot], ZOOM_CPM[zoom], &out);
            holes += count_holes(&out.world);
        }
        /* topdown: no cell is left unwritten */
        CHECK_INT(holes, 0);
    }
    view_out_free(&out);
}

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

TEST(topdown_hill_below_the_screen_is_lifted_into_it) {
    static Sim w;
    ground_hill(&w);
    ViewOut out;
    REQUIRE(view_out_init(&out, SCREEN_COLS, SCREEN_ROWS));
    for (int32_t zoom = 0; zoom < ZOOM_STEPS; zoom++) {
        float rows_per_m = ZOOM_CPM[zoom] / CELL_ASPECT;
        Vec3 hill_just_below = { HILL_X_M, HILL_Y_M + (SCREEN_ROWS / 2 + 2) / rows_per_m, 0 };
        ViewFrame f = draw_topdown(&w, hill_just_below, ZOOM_CPM[zoom], &out);
        CellPos bottom = { out.world.cols / 2, out.world.rows - 1 };
        float depth_m = out.world.depth_m[bottom.col + bottom.row * out.world.cols];
        ScreenPos centre = { (float)bottom.col + 0.5f, (float)bottom.row + 0.5f, depth_m };
        /* the rows under a hill below the screen are filled */
        CHECK_INT(count_holes(&out.world), 0);
        /* the bottom row shows the hill's flank */
        CHECK(view_unproject(&f, centre).z > 1.0f);
    }
    view_out_free(&out);
}

/* The wall is 3 m high up to y = 62, so its top shows where level ground at y = 64.1 would. The
 * bottom row looks at level ground at y = 63.6: past the wall, but under its top. */
TEST(topdown_wall_top_reaches_in_from_below_the_screen) {
    static Sim wall;
    ground_wall(&wall);
    ViewOut out;
    REQUIRE(view_out_init(&out, 40, 20)); /* 21 rows: the bottom one is centred 10.5 under */
    ViewFrame f = draw_topdown(&wall, (Vec3){ 40, 63.6f + 10.5f / 4, 0 }, 8, &out);
    int32_t bottom = 20 + 20 * out.world.cols;
    ScreenPos centre = { 20.5f, 20.5f, out.world.depth_m[bottom] };
    CHECK_NEAR(view_unproject(&f, centre).z, 3, 0.2);
    view_out_free(&out);
}

/* On level ground the metre a cell shows is known exactly: the one under the point that projects
 * to the cell's centre. So the cell must look like that place, asked for on its own; a pass that
 * lands its samples half a row out, or keys the looks on anything but the world, fails here. */
TEST(topdown_level_ground_shows_the_projected_place) {
    static Sim w;
    ground_level(&w, PLATEAU_HEIGHT_M);
    ViewOut out;
    REQUIRE(view_out_init(&out, SCREEN_COLS, SCREEN_ROWS));
    const ViewFrame f = draw_topdown(&w, (Vec3){ 40.3f, 50.6f, 0 }, 8, &out);
    const LookLattice lattice = { 1 / f.cpm, 1 / f.rpm, { 0, 0 } };
    float level[GROUND_LOOK_COLS + 2], no_streams[GROUND_LOOK_COLS] = { 0 };
    const int32_t soil[GROUND_LOOK_COLS] = { GROUND_EARTH };
    for (int32_t i = 0; i < GROUND_LOOK_COLS + 2; i++) {
        level[i] = PLATEAU_HEIGHT_M;
    }
    int32_t wrong_place = 0, plain = 0;
    for (int32_t row = 0; row < out.world.rows; row++) {
        const float y = f.origin.y - ((float)row + 0.5f) / f.rpm - PLATEAU_HEIGHT_M * OBLIQUE_Z;
        const LookSpan span = { f.origin_col, floor_to_i32(-y * f.rpm), GROUND_LOOK_COLS, 1 };
        const LookRelief relief = { level,      level, level, no_streams, no_streams,
                                    no_streams, soil,  NULL,  NULL };
        LookMemory memory = { .row = INT32_MIN };
        LookCode codes[GROUND_LOOK_COLS];
        ground_look_row(&lattice, TERRAIN_NO_SEA, span, &relief, &memory, codes);
        for (int32_t col = 0; col < span.count; col++) {
            const Cell want = out.ground_palette->cells[codes[col]].cell;
            const Cell seen = out.world.cells[col + row * out.world.cols];
            wrong_place += memcmp(&want, &seen, sizeof want) != 0;
            plain += seen.glyph == GLYPH_PAPER;
        }
    }
    CHECK_INT(wrong_place, 0);
    CHECK(plain > 0 && plain < out.world.rows * GROUND_LOOK_COLS * 9 / 10); /* a pattern */
    view_out_free(&out);
}

/* the golden picture: a slow march along every column, 16 samples per row, keeps the nearest
 * ground that reaches each cell; the fast pass must show ground at that depth or just behind it */
TEST(topdown_ground_matches_a_fine_march) {
    static const Vec3 SPOTS[] = { { HILL_X_M, HILL_Y_M - 6, 0 },
                                  { HILL_X_M - 7, HILL_Y_M + 4, 0 } };
    static Sim w;
    ground_hill(&w);
    ViewOut out;
    REQUIRE(view_out_init(&out, SCREEN_COLS, SCREEN_ROWS));
    for (int32_t zoom = 0; zoom < ZOOM_STEPS; zoom++) {
        for (size_t spot = 0; spot < sizeof SPOTS / sizeof SPOTS[0]; spot++) {
            ViewFrame f = draw_topdown(&w, SPOTS[spot], ZOOM_CPM[zoom], &out);
            /* topdown: every cell's depth agrees with the reference march */
            CHECK_INT(count_cells_off_the_march(&w, &f, &out.world), 0);
        }
    }
    view_out_free(&out);
}

/* what the light pass will rely on: a ground cell's depth leads back to the ground */
TEST(topdown_ground_cells_unproject_onto_the_terrain) {
    static Sim w;
    ground_hill(&w);
    ViewOut out;
    REQUIRE(view_out_init(&out, SCREEN_COLS, SCREEN_ROWS));
    for (int32_t zoom = 0; zoom < ZOOM_STEPS; zoom++) {
        Vec3 beside_the_hill = { HILL_X_M + 3, HILL_Y_M - 4, 0 };
        ViewFrame f = draw_topdown(&w, beside_the_hill, ZOOM_CPM[zoom], &out);
        float worst_m = 0;
        for (int32_t i = 0; i < out.world.cols * out.world.rows; i++) {
            ScreenPos centre = { (float)(i % out.world.cols) + 0.5f,
                                 (float)(i / out.world.cols) + 0.5f, out.world.depth_m[i] };
            Vec3 p = view_unproject(&f, centre);
            worst_m = fmaxf(worst_m, fabsf(p.z - terrain_height(&w.terrain, p.x, p.y)));
        }
        /* topdown: a ground cell unprojects to a point on the terrain */
        CHECK(worst_m < SURFACE_TOLERANCE_ROWS / f.rpm);
    }
    view_out_free(&out);
}

/* a 3 m wall across the map: its far side drops away from the camera, so the strip of ground
 * right behind it must not appear, and its near face must be filled without gaps */
TEST(topdown_wall_hides_the_ground_behind_it) {
    static Sim w;
    ground_wall(&w);
    ViewOut out;
    REQUIRE(view_out_init(&out, SCREEN_COLS, SCREEN_ROWS));
    float hidden_from_m = WALL_NORTH_POST + 1.2f; /* past the wall's far ramp */
    float hidden_to_m = WALL_NORTH_POST + WALL_HEIGHT_M * OBLIQUE_Z - 0.3f;
    for (int32_t zoom = 0; zoom < ZOOM_STEPS; zoom++) {
        Vec3 on_the_wall = { 40, WALL_NORTH_POST, 0 };
        ViewFrame f = draw_topdown(&w, on_the_wall, ZOOM_CPM[zoom], &out);
        int32_t hidden_ground_shown = 0, wall_top_cells = 0;
        for (int32_t i = 0; i < out.world.cols * out.world.rows; i++) {
            ScreenPos centre = { (float)(i % out.world.cols) + 0.5f,
                                 (float)(i / out.world.cols) + 0.5f, out.world.depth_m[i] };
            Vec3 p = view_unproject(&f, centre);
            hidden_ground_shown += p.y > hidden_from_m && p.y < hidden_to_m;
            wall_top_cells += p.z > WALL_HEIGHT_M - SURFACE_TOLERANCE_ROWS / f.rpm;
        }
        /* the wall's near face is filled */
        CHECK_INT(count_holes(&out.world), 0);
        /* the top of the wall is in the picture */
        CHECK(wall_top_cells > out.world.cols);
        /* the ground in the wall's shadow is not drawn */
        CHECK_INT(hidden_ground_shown, 0);
    }
    view_out_free(&out);
}

/* a steep face whose foot is on the picture and whose top is above it: the samples that land
 * above the first row still fill the rows under them */
TEST(topdown_face_that_leaves_the_picture_at_the_top_has_no_holes) {
    static Sim cliff;
    ViewOut out;
    REQUIRE(view_out_init(&out, SCREEN_COLS, SCREEN_ROWS));
    for (int32_t zoom = 0; zoom < ZOOM_STEPS; zoom++) {
        float rows_per_m = ZOOM_CPM[zoom] / CELL_ASPECT;
        ground_cliff(&cliff, 70, 5);
        int32_t holes = 0;
        for (float foot_row = 0; foot_row < 6; foot_row += 0.25f) {
            float foot_below_the_top_m = foot_row / rows_per_m;
            float look_at_y_m = 70 + foot_below_the_top_m - SCREEN_ROWS / 2 / rows_per_m;
            draw_topdown(&cliff, (Vec3){ 40, look_at_y_m, 0 }, ZOOM_CPM[zoom], &out);
            holes += count_holes(&out.world);
        }
        CHECK_INT(holes, 0);
    }
    view_out_free(&out);
}

/* The light comes from the south: ground that rises to the north faces it. A slope of 0.3 gains
 * 2.4 * 0.3 / 1.3 stops, 1.47 times the light, and one that faces away loses as many. */
TEST(topdown_south_slope_is_brighter_than_level_and_north_slope_is_darker) {
    static Sim ground;
    ViewOut out;
    REQUIRE(view_out_init(&out, SCREEN_COLS, SCREEN_ROWS));
    const Vec3 middle = { 40, 62, 0.6f }; /* half way up either slope */
    const float level = middle_light(level_ground(), (Vec3){ 40, 62, 0 }, &out);
    ground_cliff(&ground, 60, 0.3f);
    CHECK_REL(middle_light(&ground, middle, &out) / level, 1.47, 0.05);
    ground_cliff(&ground, 60, -0.3f);
    CHECK_REL(middle_light(&ground, middle, &out) / level, 0.681, 0.05);
    view_out_free(&out);
}

/* The slope of a cell comes from its neighbours, and the ones past the picture's edge count too: a
 * plane that climbs to the east is as bright in the first and the last column as between them. */
TEST(topdown_first_and_last_column_are_lit_like_the_others) {
    static Sim ground;
    ViewOut out;
    REQUIRE(view_out_init(&out, 159, SCREEN_ROWS));
    const float slopes[] = { 0.4f, -0.4f };
    for (int32_t i = 0; i < 2; i++) {
        ground_plane(&ground, slopes[i], 64, 0);
        draw_topdown(&ground, (Vec3){ 64, 64, 0 }, 8, &out);
        const Grid *g = &out.world;
        const CellPos column = { 1, g->rows - 1 };
        const float first = mean_paper(g, (CellPos){ 0, 0 }, column).g;
        const float last = mean_paper(g, (CellPos){ g->cols - 1, 0 }, column).g;
        const float all = mean_paper(g, (CellPos){ 0, 0 }, (CellPos){ g->cols, g->rows }).g;
        CHECK_REL(first, all, 0.05);
        CHECK_REL(last, all, 0.05);
    }
    view_out_free(&out);
}

/* A walk in small steps with one ViewOut, which keeps what it knows of the ground, and each picture
 * drawn anew with a fresh one: the same cells. The ground changes on the way, and the zoom. */
TEST(topdown_ground_kept_from_frame_to_frame_is_the_ground_drawn_anew) {
    static Sim w;
    ground_hill(&w);
    ViewOut kept;
    REQUIRE(view_out_init(&kept, SCREEN_COLS, SCREEN_ROWS));
    int32_t differing = 0;
    for (int32_t step = 0; step < 24; step++) {
        const Vec3 at = { HILL_X_M - 6 + (float)(step * step % 17) * 0.37f,
                          HILL_Y_M - 9 + (float)step * 0.61f, 0 };
        const float cpm = ZOOM_CPM[step / 10];
        if (step == 5) {
            terrain_add_hill(&w.terrain, (Vec2){ HILL_X_M, HILL_Y_M + 8 }, 5, 2); /* rock */
        }
        ViewOut anew;
        REQUIRE(view_out_init(&anew, SCREEN_COLS, SCREEN_ROWS));
        for (int32_t view = 0; view < VIEW_KIND_COUNT; view++) {
            if (view == VIEW_TOPDOWN) {
                draw_topdown(&w, at, cpm, &kept);
                draw_topdown(&w, at, cpm, &anew);
            } else {
                draw_side(&w, at, cpm, &kept);
                draw_side(&w, at, cpm, &anew);
            }
            differing += cells_that_differ(&kept.world, &anew.world);
        }
        view_out_free(&anew);
    }
    CHECK_INT(differing, 0);
    view_out_free(&kept);
}

/* a relief of more rows than are kept at a time: 80 m of height in a picture 20 m wide */
TEST(topdown_relief_larger_than_the_sheet_has_no_holes) {
    static Sim cliff;
    ground_cliff(&cliff, 64, 20);
    ViewOut out;
    REQUIRE(view_out_init(&out, SCREEN_COLS, SCREEN_ROWS));
    const float rows_of_relief = 80 * 16 / CELL_ASPECT * OBLIQUE_Z;
    CHECK(rows_of_relief > 0.8f * GROUND_SHEET_ROWS);
    draw_topdown(&cliff, (Vec3){ 64, 64, 0 }, 32, &out);
    CHECK_INT(count_holes(&out.world), 0);
    draw_topdown(&cliff, (Vec3){ 64, 66, 40 }, 32, &out);
    CHECK_INT(count_holes(&out.world), 0);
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

static ViewFrame draw_topdown(const Sim *sim, Vec3 look_at, float cpm, ViewOut *out) {
    Camera camera = { look_at, look_at, cpm };
    ViewScene scene = { sim, &camera, 1.0f, look_at, 0 };
    view_draw(VIEW_TOPDOWN, &scene, out);
    return view_frame_make(VIEW_TOPDOWN, &scene, &out->world);
}

static void draw_side(const Sim *sim, Vec3 look_at, float cpm, ViewOut *out) {
    Camera camera = { look_at, look_at, cpm };
    ViewScene scene = { sim, &camera, 1.0f, look_at, 0 };
    view_draw(VIEW_SIDE, &scene, out);
}

/* top-down at 8 cells per metre: the light of the paper in the middle rows, all of it the same
 * earth
 */
static float middle_light(const Sim *sim, Vec3 look_at, ViewOut *out) {
    draw_topdown(sim, look_at, 8, out);
    return mean_paper(&out->world, (CellPos){ 0, out->world.rows / 2 - 2 },
                      (CellPos){ out->world.cols, 4 })
        .g;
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

/* one shade up or down is allowed: the sums of the noise are rounded differently from other
 * beginnings */
static int32_t cells_that_differ(const Grid *a, const Grid *b) {
    int32_t differing = 0;
    for (int32_t i = 0; i < a->cols * a->rows; i++) {
        const Cell p = a->cells[i], q = b->cells[i];
        differing += p.glyph != q.glyph || a->depth_m[i] != b->depth_m[i] ||
                     (a->flags[i] & CELL_SOLID) != (b->flags[i] & CELL_SOLID) ||
                     fabsf(paper_of(a, i).g - paper_of(b, i).g) > 0.1f * paper_of(a, i).g;
    }
    return differing;
}

static int32_t count_holes(const Grid *g) {
    int32_t holes = 0;
    for (int32_t i = 0; i < g->cols * g->rows; i++) {
        holes += g->cells[i].glyph == GLYPH_NONE || g->depth_m[i] >= DEPTH_FAR_M;
    }
    return holes;
}

static int32_t count_cells_off_the_march(const Sim *sim, const ViewFrame *f, const Grid *g) {
    int32_t off = 0;
    float step_m = 1 / (f->rpm * MARCH_STEPS_PER_ROW);
    float slack_m = MARCH_DEPTH_SLACK_ROWS / f->rpm;
    WorldRect ground = view_world_rect(f, 0, MARCH_MARGIN_M);
    for (int32_t col = 0; col < g->cols; col++) {
        float x = view_column_x(f, col);
        int32_t top = g->rows;
        for (float y = ground.y0; y < ground.y1 + step_m && top > 0; y += step_m) {
            ScreenPos at = view_project(f, (Vec3){ x, y, terrain_height(&sim->terrain, x, y) });
            int32_t row = floor_to_i32(at.row) < 0 ? 0 : floor_to_i32(at.row);
            for (int32_t filled = row; filled < top; filled++) {
                float behind_m = g->depth_m[col + filled * g->cols] - at.depth_m;
                off += !(behind_m > -step_m * 2 && behind_m < slack_m);
            }
            top = row < top ? row : top;
        }
        off += top; /* rows the march never reached */
    }
    return off;
}
