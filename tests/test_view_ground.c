/* the ground passes of both views: no holes, the right metre in each cell, true depth */
#include "check.h"

#include <math.h>
#include <stddef.h>

#include "view.h"
#include "view_topdown.h"
#include "view_worlds.h"

#define SCREEN_COLS 320
#define SCREEN_ROWS 90
#define ZOOM_STEPS 3
#define HILL_X_M 64.0f
#define HILL_Y_M 64.0f
#define MARCH_STEPS_PER_ROW 16      /* the reference march samples the ground this finely */
#define MARCH_MARGIN_M 3.0f         /* taller than the hill: how far beyond the screen it starts */
#define MARCH_DEPTH_SLACK_ROWS 4.0f /* a drawn cell may be this many rows of ground farther */
#define SURFACE_TOLERANCE_ROWS 2.0f
#define PLATEAU_HEIGHT_M 0.5f /* lifts the ground 1.4 rows at 8 cells per metre */

static const float ZOOM_CPM[ZOOM_STEPS] = { 8, 16, 32 };

static ViewFrame draw_topdown(const World *w, Vec3 look_at, float cpm, ViewOut *out);
static int32_t count_holes(const Grid *g);
static int32_t count_cells_off_the_march(const World *w, const ViewFrame *f, const Grid *g);

/* every cell of the grid shows ground: on the hill, beside it, on flat ground and at the
 * world's corners, at every zoom */
TEST(topdown_ground_has_no_holes) {
    static const Vec3 SPOTS[] = { { HILL_X_M, HILL_Y_M - 6, 0 },
                                  { HILL_X_M, HILL_Y_M, 0 },
                                  { HILL_X_M + 5, HILL_Y_M + 6, 0 },
                                  { 20, 20, 0 },
                                  { 1, 1, 0 },
                                  { 126.5f, 126.5f, 0 } };
    World w;
    world_init(&w, 1);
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
    World w;
    world_init(&w, 1);
    ViewOut out;
    REQUIRE(view_out_init(&out, SCREEN_COLS, SCREEN_ROWS));
    for (int32_t i = 0; i < ZOOM_STEPS * (int32_t)(sizeof SPOTS / sizeof SPOTS[0]); i++) {
        Vec3 spot = SPOTS[i / ZOOM_STEPS];
        spot.z = terrain_height(&w.terrain, spot.x, spot.y);
        Camera camera = { spot, spot, ZOOM_CPM[i % ZOOM_STEPS] };
        ViewScene scene = { &w, &camera, 1.0f, spot };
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
    World w;
    world_init(&w, 1);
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

/* On level ground the metre a cell shows is known exactly: the one under the point that
 * projects to the cell's centre. The checker makes it visible, so a pass that lands its samples
 * half a row out, or keys the checker on anything but the world, fails here. */
TEST(topdown_level_ground_shows_the_projected_metres) {
    static World w;
    world_init_level(&w, PLATEAU_HEIGHT_M);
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
    World w;
    world_init(&w, 1);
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
    World w;
    world_init(&w, 1);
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
    static World w;
    world_init_wall(&w);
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

static ViewFrame draw_topdown(const World *w, Vec3 look_at, float cpm, ViewOut *out) {
    Camera camera = { look_at, look_at, cpm };
    ViewScene scene = { w, &camera, 1.0f, look_at };
    view_draw(VIEW_TOPDOWN, &scene, out);
    return view_frame_make(VIEW_TOPDOWN, &scene, &out->world);
}

static int32_t count_holes(const Grid *g) {
    int32_t holes = 0;
    for (int32_t i = 0; i < g->cols * g->rows; i++) {
        holes += g->cells[i].glyph == GLYPH_NONE || g->depth_m[i] >= DEPTH_FAR_M;
    }
    return holes;
}

static int32_t count_cells_off_the_march(const World *w, const ViewFrame *f, const Grid *g) {
    int32_t off = 0;
    float step_m = 1 / (f->rpm * MARCH_STEPS_PER_ROW);
    float slack_m = MARCH_DEPTH_SLACK_ROWS / f->rpm;
    WorldRect ground = view_world_rect(f, 0, MARCH_MARGIN_M);
    for (int32_t col = 0; col < g->cols; col++) {
        float x = view_column_x(f, col);
        int32_t top = g->rows;
        for (float y = ground.y0; y < ground.y1 + step_m && top > 0; y += step_m) {
            ScreenPos at = view_project(f, (Vec3){ x, y, terrain_height(&w->terrain, x, y) });
            int32_t row = floor_to_int(at.row) < 0 ? 0 : floor_to_int(at.row);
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
