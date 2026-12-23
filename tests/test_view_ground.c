/* the ground passes of both views: no holes, the right metre in each cell, true depth */
#include "check.h"

#include <math.h>
#include <stddef.h>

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
static Cell middle_light_cell(const Sim *sim, Vec3 look_at, ViewOut *out);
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
        ViewScene scene = { &w, &camera, 1.0f, spot, NULL, 0 };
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

/* On level ground the metre a cell shows is known exactly: the one under the point that
 * projects to the cell's centre. The checker makes it visible, so a pass that lands its samples
 * half a row out, or keys the checker on anything but the world, fails here. */
TEST(topdown_level_ground_shows_the_projected_metres) {
    static Sim w;
    ground_level(&w, PLATEAU_HEIGHT_M);
    ViewOut out;
    REQUIRE(view_out_init(&out, SCREEN_COLS, SCREEN_ROWS));
    ViewFrame f = draw_topdown(&w, (Vec3){ 40.3f, 50.6f, 0 }, 8, &out);
    int32_t wrong_metre = 0;
    for (int32_t i = 0; i < out.world.cols * out.world.rows; i++) {
        float centre_row = (float)(i / out.world.cols) + 0.5f;
        float y = f.origin.y - centre_row / f.rpm - PLATEAU_HEIGHT_M * OBLIQUE_Z;
        bool light = terrain_checker_light(view_column_x(&f, i % out.world.cols), y);
        wrong_metre += out.world.cells[i].glyph != cell_of(light ? ':' : '.', (Rgb){ 0 }).glyph;
    }
    /* topdown: each cell shows the metre under its centre */
    CHECK_INT(wrong_metre, 0);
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

/* the light comes from the south: ground that rises to the north faces it */
TEST(topdown_south_slope_is_brighter_than_level_and_north_slope_is_darker) {
    static Sim ground;
    ViewOut out;
    REQUIRE(view_out_init(&out, SCREEN_COLS, SCREEN_ROWS));
    const Vec3 middle = { 40, 62, 0.6f }; /* half way up either slope */
    ground_cliff(&ground, 60, 0.3f);
    int32_t facing_south = middle_light_cell(&ground, middle, &out).g;
    ground_cliff(&ground, 60, -0.3f);
    int32_t facing_north = middle_light_cell(&ground, middle, &out).g;
    int32_t level = middle_light_cell(level_ground(), (Vec3){ 40, 62, 0 }, &out).g;
    CHECK_NEAR(facing_south, level * 1.42, 2); /* 1.4 times the slope */
    CHECK_NEAR(facing_north, level * 0.58, 2);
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
    CHECK_INT(out.world.flags[surface], CELL_SOLID); /* the slope behind the line */
    CHECK_INT(out.world.flags[surface + out.world.cols], CELL_SOLID);
    view_out_free(&out);
}

TEST(side_surface_line_of_level_ground_has_the_sky_behind_it) {
    ViewOut out;
    REQUIRE(view_out_init(&out, 40, 20));
    draw_side(level_ground(), (Vec3){ 20, 62, 0 }, 8, &out);
    const int32_t surface = 20 + 15 * out.world.cols;
    CHECK_INT(out.world.cells[surface].glyph, cell_of('_', (Rgb){ 0 }).glyph);
    CHECK_INT(out.world.flags[surface], 0);
    CHECK_INT(out.world.flags[surface + out.world.cols], CELL_SOLID);
    view_out_free(&out);
}

/* A 1 m step 25 m behind the focus: inside the 30 m, and its brightness is 1 / (1 + 25 / 20). */
TEST(side_land_25_m_behind_is_drawn_at_four_ninths_brightness) {
    static Sim ground;
    ground_cliff(&ground, 64, 1);
    ViewOut out;
    REQUIRE(view_out_init(&out, 40, 20));
    draw_side(&ground, (Vec3){ 20, 40, 0 }, 8, &out);
    int32_t light = 0, dark = 0, other = 0;
    for (int32_t i = 0; i < out.world.cols * out.world.rows; i++) {
        if (out.world.depth_m[i] != 65) {
            continue;
        }
        light += out.world.cells[i].g == 84 * 4 / 9;
        dark += out.world.cells[i].g == 60 * 4 / 9;
        other += out.world.cells[i].g != 84 * 4 / 9 && out.world.cells[i].g != 60 * 4 / 9;
    }
    CHECK(light > 0 && dark > 0);
    CHECK_INT(other, 0);
    view_out_free(&out);
}

static ViewFrame draw_topdown(const Sim *sim, Vec3 look_at, float cpm, ViewOut *out) {
    Camera camera = { look_at, look_at, cpm };
    ViewScene scene = { sim, &camera, 1.0f, look_at, NULL, 0 };
    view_draw(VIEW_TOPDOWN, &scene, out);
    return view_frame_make(VIEW_TOPDOWN, &scene, &out->world);
}

static void draw_side(const Sim *sim, Vec3 look_at, float cpm, ViewOut *out) {
    Camera camera = { look_at, look_at, cpm };
    ViewScene scene = { sim, &camera, 1.0f, look_at, NULL, 0 };
    view_draw(VIEW_SIDE, &scene, out);
}

/* top-down at 8 cells per metre: the cell of a light checker square nearest right of the middle */
static Cell middle_light_cell(const Sim *sim, Vec3 look_at, ViewOut *out) {
    draw_topdown(sim, look_at, 8, out);
    int32_t i = out->world.cols / 2 + out->world.rows / 2 * out->world.cols;
    while (out->world.cells[i].glyph != cell_of(':', (Rgb){ 0 }).glyph) {
        i++;
    }
    return out->world.cells[i];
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
