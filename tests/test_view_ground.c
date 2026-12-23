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
    for (int32_t i = 0; i < GROUND_LOOK_COLS + 2; i++) {
        level[i] = PLATEAU_HEIGHT_M;
    }
    int32_t wrong_place = 0, plain = 0;
    for (int32_t row = 0; row < out.world.rows; row++) {
        const float y = f.origin.y - ((float)row + 0.5f) / f.rpm - PLATEAU_HEIGHT_M * OBLIQUE_Z;
        const LookSpan span = { f.origin_col, floor_to_i32(-y * f.rpm), GROUND_LOOK_COLS };
        const LookRelief relief = { level, level, level, no_streams };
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
 * 2.4 * 0.3 / 1.3 stops, 1.47 times the light, and one that faces away loses 4.5 * 0.3 / 1.3. */
TEST(topdown_south_slope_is_brighter_than_level_and_north_slope_is_darker) {
    static Sim ground;
    ViewOut out;
    REQUIRE(view_out_init(&out, SCREEN_COLS, SCREEN_ROWS));
    const Vec3 middle = { 40, 62, 0.6f }; /* half way up either slope */
    const float level = middle_light(level_ground(), (Vec3){ 40, 62, 0 }, &out);
    ground_cliff(&ground, 60, 0.3f);
    CHECK_REL(middle_light(&ground, middle, &out) / level, 1.47, 0.05);
    ground_cliff(&ground, 60, -0.3f);
    CHECK_REL(middle_light(&ground, middle, &out) / level, 0.487, 0.05);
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
            const size_t cells = (size_t)(kept.world.cols * kept.world.rows);
            differing += memcmp(kept.world.cells, anew.world.cells, cells * sizeof(Cell)) != 0;
            differing += memcmp(kept.world.flags, anew.world.flags, cells) != 0;
            differing += memcmp(kept.world.depth_m, anew.world.depth_m, cells * 4) != 0;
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

/* The hill climbs half a metre per metre to the east and is 10 m high at the look-at point. At
 * 8 cells per metre a column is 1/8 m, so the surface rises a quarter row per column. The middle
 * column's centre is 1/16 m east of the look-at point. */
TEST(side_surface_row_and_glyph_follow_the_slope) {
    static Sim ground;
    ViewOut out;
    REQUIRE(view_out_init(&out, 40, 20)); /* 41 x 21: middle column 20, look-at height on row 15 */
    static const struct {
        float slope;
        int32_t col, row;
        char glyph;
    } SURFACE[] = {
        { 0.5f, 12, 16, '/' },   { 0.5f, 20, 14, '/' },   { 0.5f, 28, 12, '/' },
        { -0.5f, 12, 13, '\\' }, { -0.5f, 20, 15, '\\' }, { -0.5f, 28, 17, '\\' },
        { 0.25f, 28, 13, '_' },
    };
    for (int32_t i = 0; i < (int32_t)(sizeof SURFACE / sizeof SURFACE[0]); i++) {
        ground_plane(&ground, SURFACE[i].slope, 20, 10);
        draw_side(&ground, (Vec3){ 20, 20, 10 }, 8, &out);
        const Cell *column = out.world.cells + SURFACE[i].col;
        CHECK_INT(column[(SURFACE[i].row - 1) * out.world.cols].glyph, GLYPH_NONE);
        CHECK_INT(column[SURFACE[i].row * out.world.cols].glyph,
                  cell_of(SURFACE[i].glyph, (Rgb){ 0 }).glyph);
    }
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
    int32_t surface = 20 + 15 * out.world.cols;
    CHECK_INT(out.world.cells[surface].glyph, cell_of('_', (Rgb){ 0 }).glyph);
    CHECK_NEAR(out.world.depth_m[surface], 62.0, 0.0);
    CHECK(out.world.flags[surface] & CELL_SOLID); /* the slope behind the line */
    CHECK(out.world.flags[surface + out.world.cols] & CELL_SOLID);
    view_out_free(&out);
}

TEST(side_surface_line_of_level_ground_has_the_sky_behind_it) {
    ViewOut out;
    REQUIRE(view_out_init(&out, 40, 20));
    draw_side(level_ground(), (Vec3){ 20, 62, 0 }, 8, &out);
    const int32_t surface = 20 + 15 * out.world.cols;
    CHECK_INT(out.world.cells[surface].glyph, cell_of('_', (Rgb){ 0 }).glyph);
    CHECK_INT(out.world.flags[surface], 0);
    CHECK(out.world.flags[surface + out.world.cols] & CELL_SOLID);
    view_out_free(&out);
}

/* A step 25 m behind the focus: 1/e of its own colour is left, the rest is the air's, which is as
 * bright as the sky. The turf is { 0.0042, 0.0062, 0.0024 }, the air { 0.0085, 0.0110, 0.0165 }. */
TEST(side_land_25_m_behind_has_turned_pale_and_blue) {
    static Sim ground;
    ground_cliff(&ground, 64, 1);
    ViewOut out;
    REQUIRE(view_out_init(&out, 40, 20));
    draw_side(&ground, (Vec3){ 20, 40, 0 }, 8, &out);
    Rgbf sum = { 0, 0, 0 };
    float cells = 0;
    for (int32_t i = 0; i < out.world.cols * out.world.rows; i++) {
        if (out.world.depth_m[i] == 65) {
            sum = rgbf_add(sum, paper_of(&out.world, i));
            cells++;
        }
    }
    REQUIRE(cells > 0);
    CHECK_REL(sum.r / cells, 0.0069, 0.1);
    CHECK_REL(sum.g / cells, 0.0092, 0.1);
    CHECK_REL(sum.b / cells, 0.0113, 0.1);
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
    CHECK_INT(g->cells[surface * g->cols].glyph, cell_of('_', (Rgb){ 0 }).glyph);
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
