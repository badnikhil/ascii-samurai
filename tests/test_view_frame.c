/* the projection contract: what view_project / view_unproject promise in both views */
#include "selftest.h"

#include <math.h>
#include <stdlib.h>

#include "check.h"
#include "rng.h"
#include "view.h"
#include "view_side.h"
#include "view_topdown.h"

#define GRID_COLS 321
#define GRID_ROWS 91
#define ZOOM_STEPS 3
#define SAMPLE_POINTS 1000
#define ROUND_TRIP_TOLERANCE_M 0.001f
#define SPREAD_M 20.0f /* sample points lie this far around the camera */
#define CELL_TOLERANCE 1e-3f
#define CAMERA_STEP_M 0.001f /* the slow camera moves this far per frame on every axis */
#define CAMERA_FRAMES 3000

static const float ZOOM_CPM[ZOOM_STEPS] = { 8, 16, 32 };
static const Vec3 LOOK_AT = { 64.37f, 61.21f, 1.3f };

static int32_t test_unproject_inverts_project(void);
static int32_t test_topdown_follows_its_formulas(void);
static int32_t test_side_follows_its_formulas(void);
static int32_t test_look_at_lands_where_the_view_centres_it(void);
static int32_t test_grid_cells_are_world_cells(void);
static int32_t test_projection_is_continuous_under_a_slow_camera(void);
static int32_t test_world_rect_holds_what_the_grid_shows(void);
static ViewFrame frame_at(ViewKind kind, Vec3 look_at, float cpm);
static Vec3 point_near(Rng *rng, Vec3 centre);

int32_t test_view_frame_run(void) {
    return test_unproject_inverts_project() + test_topdown_follows_its_formulas() +
           test_side_follows_its_formulas() + test_look_at_lands_where_the_view_centres_it() +
           test_grid_cells_are_world_cells() + test_projection_is_continuous_under_a_slow_camera() +
           test_world_rect_holds_what_the_grid_shows();
}

static int32_t test_unproject_inverts_project(void) {
    int32_t failures = 0;
    Rng rng;
    rng_seed(&rng, 11);
    for (int32_t v = 0; v < VIEW_KIND_COUNT; v++) {
        for (int32_t zoom = 0; zoom < ZOOM_STEPS; zoom++) {
            ViewFrame f = frame_at((ViewKind)v, LOOK_AT, ZOOM_CPM[zoom]);
            float worst_m = 0;
            for (int32_t i = 0; i < SAMPLE_POINTS; i++) {
                Vec3 p = point_near(&rng, LOOK_AT);
                Vec3 q = view_unproject(&f, view_project(&f, p));
                worst_m = fmaxf(worst_m, fabsf(q.x - p.x));
                worst_m = fmaxf(worst_m, fabsf(q.y - p.y));
                worst_m = fmaxf(worst_m, fabsf(q.z - p.z));
            }
            CHECK(worst_m < ROUND_TRIP_TOLERANCE_M, "unproject(project(p)) is p within 1 mm");
        }
    }
    return failures;
}

static int32_t test_topdown_follows_its_formulas(void) {
    int32_t failures = 0;
    ViewFrame f = frame_at(VIEW_TOPDOWN, LOOK_AT, 8);
    Vec3 p = { 60, 58, 2 };
    ScreenPos at = view_project(&f, p);
    ScreenPos east = view_project(&f, (Vec3){ p.x + 1, p.y, p.z });
    ScreenPos north = view_project(&f, (Vec3){ p.x, p.y + 1, p.z });
    ScreenPos up = view_project(&f, (Vec3){ p.x, p.y, p.z + 1 });
    CHECK(fabsf(east.col - at.col - f.cpm) < CELL_TOLERANCE && east.row == at.row,
          "a metre east is cpm columns to the right");
    CHECK(fabsf(at.row - north.row - f.rpm) < CELL_TOLERANCE && north.col == at.col,
          "a metre north is rpm rows up the screen");
    CHECK(fabsf(at.row - up.row - f.rpm * OBLIQUE_Z) < CELL_TOLERANCE,
          "a metre of height is OBLIQUE_Z of a metre north");
    CHECK(fabsf(at.depth_m - (p.y - p.z / OBLIQUE_Z)) < CELL_TOLERANCE,
          "depth = y - z / OBLIQUE_Z");
    ScreenPos along_ray = view_project(&f, (Vec3){ p.x, p.y + OBLIQUE_Z, p.z - 1 });
    CHECK(fabsf(along_ray.row - at.row) < CELL_TOLERANCE && along_ray.depth_m > at.depth_m,
          "a step along the view ray stays on its cell and is farther");
    return failures;
}

static int32_t test_side_follows_its_formulas(void) {
    int32_t failures = 0;
    ViewFrame f = frame_at(VIEW_SIDE, LOOK_AT, 8);
    Vec3 p = { 60, 58, 2 };
    ScreenPos at = view_project(&f, p);
    ScreenPos north = view_project(&f, (Vec3){ p.x, p.y + 1, p.z });
    ScreenPos up = view_project(&f, (Vec3){ p.x, p.y, p.z + 1 });
    CHECK(north.col == at.col && north.row == at.row, "y does not move a point on screen");
    CHECK(at.depth_m == p.y && north.depth_m == p.y + 1, "depth = y");
    CHECK(fabsf(at.row - up.row - f.rpm) < CELL_TOLERANCE, "a metre of height is rpm rows up");
    return failures;
}

static int32_t test_look_at_lands_where_the_view_centres_it(void) {
    int32_t failures = 0;
    for (int32_t zoom = 0; zoom < ZOOM_STEPS; zoom++) {
        ViewFrame top = frame_at(VIEW_TOPDOWN, LOOK_AT, ZOOM_CPM[zoom]);
        ViewFrame side = frame_at(VIEW_SIDE, LOOK_AT, ZOOM_CPM[zoom]);
        ScreenPos on_ground = view_project(&top, (Vec3){ LOOK_AT.x, LOOK_AT.y, 0 });
        ScreenPos in_section = view_project(&side, LOOK_AT);
        float horizon_row = (float)(int32_t)(GRID_ROWS * HORIZON_FRACTION);
        CHECK(fabsf(on_ground.col - top.scroll.x - GRID_COLS / 2) < CELL_TOLERANCE &&
                  fabsf(on_ground.row - top.scroll.y - GRID_ROWS / 2) < CELL_TOLERANCE,
              "topdown: the look-at ground point is at the screen centre once scrolled");
        CHECK(fabsf(in_section.col - side.scroll.x - GRID_COLS / 2) < CELL_TOLERANCE &&
                  fabsf(in_section.row - side.scroll.y - horizon_row) < CELL_TOLERANCE,
              "side: the look-at ground height is on the horizon row once scrolled");
        CHECK(on_ground.col == in_section.col, "both views put a point on the same column");
    }
    return failures;
}

static int32_t test_grid_cells_are_world_cells(void) {
    int32_t failures = 0;
    ViewFrame f = frame_at(VIEW_TOPDOWN, LOOK_AT, 16);
    CellPos cell = { 37, 12 };
    Vec3 centre = { ((float)(f.origin_col + cell.col) + 0.5f) / f.cpm,
                    -((float)(f.origin_row + cell.row) + 0.5f) / f.rpm, 0 };
    ScreenPos at = view_project(&f, centre);
    CHECK(fabsf(at.col - ((float)cell.col + 0.5f)) < CELL_TOLERANCE &&
              fabsf(at.row - ((float)cell.row + 0.5f)) < CELL_TOLERANCE,
          "grid cell (c, r) is world cell (origin_col + c, origin_row + r)");
    CHECK(fabsf(view_column_x(&f, cell.col) - centre.x) < CELL_TOLERANCE,
          "view_column_x is the centre of the column");
    return failures;
}

/* the picture must glide: what the eye sees is the projection less the scroll */
static int32_t test_projection_is_continuous_under_a_slow_camera(void) {
    int32_t failures = 0;
    const Vec3 fixed = { 60.03f, 59.02f, 0.7f };
    for (int32_t v = 0; v < VIEW_KIND_COUNT; v++) {
        ViewFrame before = frame_at((ViewKind)v, LOOK_AT, 32);
        float glide_limit = CAMERA_STEP_M * before.cpm * 2;
        bool glides = true, steps_one_cell = true, scroll_in_range = true;
        for (int32_t i = 1; i <= CAMERA_FRAMES; i++) {
            float moved = (float)i * CAMERA_STEP_M;
            Vec3 look_at = { LOOK_AT.x + moved, LOOK_AT.y + moved, LOOK_AT.z + moved };
            ViewFrame now = frame_at((ViewKind)v, look_at, 32);
            ScreenPos a = view_project(&before, fixed), b = view_project(&now, fixed);
            glides = glides &&
                     fabsf((b.col - now.scroll.x) - (a.col - before.scroll.x)) < glide_limit &&
                     fabsf((b.row - now.scroll.y) - (a.row - before.scroll.y)) < glide_limit;
            steps_one_cell = steps_one_cell &&
                             abs(floor_to_int(b.col) - floor_to_int(a.col)) <= 1 &&
                             abs(floor_to_int(b.row) - floor_to_int(a.row)) <= 1;
            scroll_in_range = scroll_in_range && now.scroll.x >= 0 && now.scroll.x < 1 &&
                              now.scroll.y >= 0 && now.scroll.y < 1;
            before = now;
        }
        CHECK(glides, "a 1 mm camera move shifts the scrolled picture by a fraction of a cell");
        CHECK(steps_one_cell, "no point jumps more than one cell between frames");
        CHECK(scroll_in_range, "scroll stays in [0, 1)");
    }
    return failures;
}

static int32_t test_world_rect_holds_what_the_grid_shows(void) {
    int32_t failures = 0;
    const float z_min_m = -1, z_max_m = 5;
    Rng rng;
    rng_seed(&rng, 5);
    for (int32_t v = 0; v < VIEW_KIND_COUNT; v++) {
        Vec3 focus = { LOOK_AT.x, LOOK_AT.y, 0 };
        ViewFrame f = frame_at((ViewKind)v, LOOK_AT, 8);
        WorldRect r = view_world_rect(&f, z_min_m, z_max_m);
        bool holds = true;
        int32_t shown = 0;
        for (int32_t i = 0; i < SAMPLE_POINTS; i++) {
            Vec3 p = point_near(&rng, focus);
            p.z = z_min_m + (z_max_m - z_min_m) * rng_unit(&rng);
            ScreenPos at = view_project(&f, p);
            bool on_grid = at.col >= 0 && at.col < GRID_COLS && at.row >= 0 && at.row < GRID_ROWS;
            bool in_slab = p.y >= f.slab_near_y_m && p.y <= f.slab_far_y_m;
            if (on_grid && in_slab) {
                shown++;
                holds = holds && p.x >= r.x0 && p.x <= r.x1 && p.y >= r.y0 && p.y <= r.y1;
            }
        }
        CHECK(shown > SAMPLE_POINTS / 20, "the sample covers the grid");
        CHECK(holds, "every point the grid shows is inside view_world_rect");
        CHECK(fabsf(view_project(&f, (Vec3){ r.x0, focus.y, 0 }).col) < CELL_TOLERANCE &&
                  fabsf(view_project(&f, (Vec3){ r.x1, focus.y, 0 }).col - GRID_COLS) <
                      CELL_TOLERANCE,
              "the rectangle's x range is exactly the grid's columns");
        CHECK(r.y1 - r.y0 < 2 * SPREAD_M + SLAB_FAR_M, "the rectangle is bounded in y");
    }
    ViewFrame top = frame_at(VIEW_TOPDOWN, LOOK_AT, 8);
    WorldRect ground = view_world_rect(&top, 0, 0);
    CHECK(fabsf(view_project(&top, (Vec3){ ground.x0, ground.y1, 0 }).row) < CELL_TOLERANCE &&
              fabsf(view_project(&top, (Vec3){ ground.x0, ground.y0, 0 }).row - GRID_ROWS) <
                  CELL_TOLERANCE,
          "topdown: on flat ground the rectangle's y range is exactly the grid's rows");
    return failures;
}

static ViewFrame frame_at(ViewKind kind, Vec3 look_at, float cpm) {
    Camera camera = { look_at, look_at, cpm };
    ViewScene scene = { NULL, &camera, 1.0f, { look_at.x, look_at.y, 0 } };
    Grid grid = { .cols = GRID_COLS, .rows = GRID_ROWS };
    return view_frame_make(kind, &scene, &grid);
}

static Vec3 point_near(Rng *rng, Vec3 centre) {
    return (Vec3){ centre.x + SPREAD_M * (2 * rng_unit(rng) - 1),
                   centre.y + SPREAD_M * (2 * rng_unit(rng) - 1),
                   centre.z + SPREAD_M * (2 * rng_unit(rng) - 1) };
}
