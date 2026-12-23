#include "selftest.h"

#include <math.h>
#include <stdlib.h>

#include "check.h"
#include "scene.h"
#include "view.h"
#include "view_topdown.h"

#define TEST_STEPS 300
#define CENTRE_TOLERANCE_CELLS 2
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
#define WALL_HEIGHT_M 3.0f
#define WALL_SOUTH_POST 60 /* the wall stands on terrain rows 60..62 */
#define WALL_NORTH_POST 62

static const float ZOOM_CPM[ZOOM_STEPS] = { 8, 16, 32 };

static int32_t test_view_centres_marker(void);
static int32_t test_topdown_ground_has_no_holes(void);
static int32_t test_side_ground_is_solid_down_to_the_bottom_row(void);
static int32_t test_topdown_hill_below_the_screen_is_lifted_into_it(void);
static int32_t test_topdown_level_ground_shows_the_projected_metres(void);
static int32_t test_topdown_ground_matches_a_fine_march(void);
static int32_t test_topdown_ground_cells_unproject_onto_the_terrain(void);
static int32_t test_topdown_wall_hides_the_ground_behind_it(void);
static ViewFrame draw_topdown(const World *w, Vec3 look_at, float cpm, ViewOut *out);
static int32_t count_holes(const Grid *g);
static int32_t count_cells_off_the_march(const World *w, const ViewFrame *f, const Grid *g);
static void world_init_level(World *w, float height_m);
static void world_init_wall(World *w);
static int32_t test_scene_is_deterministic(const Settings *st);
static int32_t test_zoom_cycles_default_wide_close(void);
static uint32_t scene_hash_after(const Settings *st, ViewKind view, int32_t steps);

int32_t test_view_run(const Settings *st) {
    return test_view_centres_marker() + test_topdown_ground_has_no_holes() +
           test_side_ground_is_solid_down_to_the_bottom_row() +
           test_topdown_hill_below_the_screen_is_lifted_into_it() +
           test_topdown_level_ground_shows_the_projected_metres() +
           test_topdown_ground_matches_a_fine_march() +
           test_topdown_ground_cells_unproject_onto_the_terrain() +
           test_topdown_wall_hides_the_ground_behind_it() + test_scene_is_deterministic(st) +
           test_zoom_cycles_default_wide_close();
}

static int32_t test_view_centres_marker(void) {
    int32_t failures = 0;
    World w;
    world_init(&w, 1);
    world_add_entity(&w, (Vec3){ 20, 20, 0 }, 0.3f, 1.7f);
    Camera c = { { 20, 20, 0 }, { 20, 20, 0 }, 8 };
    ViewScene scene = { &w, &c, 1.0f, { 20, 20, 0 } };
    ViewOut out;
    if (!view_out_init(&out, 40, 20)) {
        CHECK(false, "view_out_init");
        return failures;
    }
    for (int32_t v = 0; v < VIEW_KIND_COUNT; v++) {
        view_draw((ViewKind)v, &scene, &out);
        int32_t lit = 0, ground = 0;
        int64_t col_sum = 0;
        for (int32_t i = 0; i < out.fine.cols * out.fine.rows; i++) {
            if (out.fine.cells[i].glyph) {
                lit++;
                col_sum += i % out.fine.cols;
            }
        }
        for (int32_t i = 0; i < out.world.cols * out.world.rows; i++) {
            ground += out.world.cells[i].glyph != GLYPH_NONE;
        }
        CHECK(lit > 0 && ground > 0, "the view draws the marker and the ground");
        CHECK(lit > 0 && llabs(col_sum / lit - out.fine.cols / 2) <= CENTRE_TOLERANCE_CELLS,
              "marker centred");
        CHECK(out.scroll.x >= 0 && out.scroll.x < 1 && out.scroll.y >= 0 && out.scroll.y < 1,
              "scroll in [0,1)");
    }
    view_out_free(&out);
    return failures;
}

/* every cell of the grid shows ground: on the hill, beside it, on flat ground and at the
 * world's corners, at every zoom */
static int32_t test_topdown_ground_has_no_holes(void) {
    int32_t failures = 0;
    static const Vec3 SPOTS[] = { { HILL_X_M, HILL_Y_M - 6, 0 },
                                  { HILL_X_M, HILL_Y_M, 0 },
                                  { HILL_X_M + 5, HILL_Y_M + 6, 0 },
                                  { 20, 20, 0 },
                                  { 1, 1, 0 },
                                  { 126.5f, 126.5f, 0 } };
    World w;
    world_init(&w, 1);
    ViewOut out;
    if (!view_out_init(&out, SCREEN_COLS, SCREEN_ROWS)) {
        CHECK(false, "view_out_init");
        return failures;
    }
    for (int32_t zoom = 0; zoom < ZOOM_STEPS; zoom++) {
        int32_t holes = 0;
        for (size_t spot = 0; spot < sizeof SPOTS / sizeof SPOTS[0]; spot++) {
            draw_topdown(&w, SPOTS[spot], ZOOM_CPM[zoom], &out);
            holes += count_holes(&out.world);
        }
        CHECK(holes == 0, "topdown: no cell is left unwritten");
    }
    view_out_free(&out);
    return failures;
}

/* side view: from the first land in a column down to the bottom row there is no gap, neither in
 * the cross-section nor between it and the land that rises further back */
static int32_t test_side_ground_is_solid_down_to_the_bottom_row(void) {
    int32_t failures = 0;
    static const Vec3 SPOTS[] = { { HILL_X_M, HILL_Y_M - 20, 0 },
                                  { HILL_X_M + 5, HILL_Y_M - 6, 0 },
                                  { 126.5f, 1, 0 } };
    World w;
    world_init(&w, 1);
    ViewOut out;
    if (!view_out_init(&out, SCREEN_COLS, SCREEN_ROWS)) {
        CHECK(false, "view_out_init");
        return failures;
    }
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
        CHECK(gaps == 0, "side: the ground is solid down to the bottom row");
    }
    view_out_free(&out);
    return failures;
}

static int32_t test_topdown_hill_below_the_screen_is_lifted_into_it(void) {
    int32_t failures = 0;
    World w;
    world_init(&w, 1);
    ViewOut out;
    if (!view_out_init(&out, SCREEN_COLS, SCREEN_ROWS)) {
        CHECK(false, "view_out_init");
        return failures;
    }
    for (int32_t zoom = 0; zoom < ZOOM_STEPS; zoom++) {
        float rows_per_m = ZOOM_CPM[zoom] / CELL_ASPECT;
        Vec3 hill_just_below = { HILL_X_M, HILL_Y_M + (SCREEN_ROWS / 2 + 2) / rows_per_m, 0 };
        ViewFrame f = draw_topdown(&w, hill_just_below, ZOOM_CPM[zoom], &out);
        CellPos bottom = { out.world.cols / 2, out.world.rows - 1 };
        float depth_m = out.world.depth_m[bottom.col + bottom.row * out.world.cols];
        ScreenPos centre = { (float)bottom.col + 0.5f, (float)bottom.row + 0.5f, depth_m };
        CHECK(count_holes(&out.world) == 0, "the rows under a hill below the screen are filled");
        CHECK(view_unproject(&f, centre).z > 1.0f, "the bottom row shows the hill's flank");
    }
    view_out_free(&out);
    return failures;
}

/* On level ground the metre a cell shows is known exactly: the one under the point that
 * projects to the cell's centre. The checker makes it visible, so a pass that lands its samples
 * half a row out, or keys the checker on anything but the world, fails here. */
static int32_t test_topdown_level_ground_shows_the_projected_metres(void) {
    int32_t failures = 0;
    static World w;
    world_init_level(&w, PLATEAU_HEIGHT_M);
    ViewOut out;
    if (!view_out_init(&out, SCREEN_COLS, SCREEN_ROWS)) {
        CHECK(false, "view_out_init");
        return failures;
    }
    ViewFrame f = draw_topdown(&w, (Vec3){ 40.3f, 50.6f, 0 }, 8, &out);
    int32_t wrong_metre = 0;
    for (int32_t i = 0; i < out.world.cols * out.world.rows; i++) {
        float centre_row = (float)(i / out.world.cols) + 0.5f;
        float y = f.origin.y - centre_row / f.rpm - PLATEAU_HEIGHT_M * OBLIQUE_Z;
        bool light = terrain_checker_light(view_column_x(&f, i % out.world.cols), y);
        wrong_metre += out.world.cells[i].glyph != cell_of(light ? ':' : '.', (Rgb){ 0 }).glyph;
    }
    CHECK(wrong_metre == 0, "topdown: each cell shows the metre under its centre");
    view_out_free(&out);
    return failures;
}

/* the golden picture: a slow march along every column, 16 samples per row, keeps the nearest
 * ground that reaches each cell; the fast pass must show ground at that depth or just behind it */
static int32_t test_topdown_ground_matches_a_fine_march(void) {
    int32_t failures = 0;
    static const Vec3 SPOTS[] = { { HILL_X_M, HILL_Y_M - 6, 0 },
                                  { HILL_X_M - 7, HILL_Y_M + 4, 0 } };
    World w;
    world_init(&w, 1);
    ViewOut out;
    if (!view_out_init(&out, SCREEN_COLS, SCREEN_ROWS)) {
        CHECK(false, "view_out_init");
        return failures;
    }
    for (int32_t zoom = 0; zoom < ZOOM_STEPS; zoom++) {
        for (size_t spot = 0; spot < sizeof SPOTS / sizeof SPOTS[0]; spot++) {
            ViewFrame f = draw_topdown(&w, SPOTS[spot], ZOOM_CPM[zoom], &out);
            CHECK(count_cells_off_the_march(&w, &f, &out.world) == 0,
                  "topdown: every cell's depth agrees with the reference march");
        }
    }
    view_out_free(&out);
    return failures;
}

/* what the light pass will rely on: a ground cell's depth leads back to the ground */
static int32_t test_topdown_ground_cells_unproject_onto_the_terrain(void) {
    int32_t failures = 0;
    World w;
    world_init(&w, 1);
    ViewOut out;
    if (!view_out_init(&out, SCREEN_COLS, SCREEN_ROWS)) {
        CHECK(false, "view_out_init");
        return failures;
    }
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
        CHECK(worst_m < SURFACE_TOLERANCE_ROWS / f.rpm,
              "topdown: a ground cell unprojects to a point on the terrain");
    }
    view_out_free(&out);
    return failures;
}

/* a 3 m wall across the map: its far side drops away from the camera, so the strip of ground
 * right behind it must not appear, and its near face must be filled without gaps */
static int32_t test_topdown_wall_hides_the_ground_behind_it(void) {
    int32_t failures = 0;
    static World w;
    world_init_wall(&w);
    ViewOut out;
    if (!view_out_init(&out, SCREEN_COLS, SCREEN_ROWS)) {
        CHECK(false, "view_out_init");
        return failures;
    }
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
        CHECK(count_holes(&out.world) == 0, "the wall's near face is filled");
        CHECK(wall_top_cells > out.world.cols, "the top of the wall is in the picture");
        CHECK(hidden_ground_shown == 0, "the ground in the wall's shadow is not drawn");
    }
    view_out_free(&out);
    return failures;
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

static void world_init_level(World *w, float height_m) {
    world_init(w, 1);
    for (int32_t i = 0; i < TERRAIN_W * TERRAIN_H; i++) {
        w->terrain.height[i] = height_m;
    }
    w->terrain.min_height_m = height_m;
    w->terrain.max_height_m = height_m;
}

static void world_init_wall(World *w) {
    world_init(w, 1);
    for (int32_t y = 0; y < TERRAIN_H; y++) {
        bool wall = y >= WALL_SOUTH_POST && y <= WALL_NORTH_POST;
        for (int32_t x = 0; x < TERRAIN_W; x++) {
            w->terrain.height[x + y * TERRAIN_W] = wall ? WALL_HEIGHT_M : 0;
        }
    }
    w->terrain.min_height_m = 0;
    w->terrain.max_height_m = WALL_HEIGHT_M;
}

static int32_t test_scene_is_deterministic(const Settings *st) {
    int32_t failures = 0;
    for (int32_t v = 0; v < VIEW_KIND_COUNT; v++) {
        ViewKind kind = (ViewKind)v;
        uint32_t a = scene_hash_after(st, kind, TEST_STEPS),
                 b = scene_hash_after(st, kind, TEST_STEPS);
        CHECK(a != 0 && a == b, "same seed + script gives the same grids, with no NaN");
        printf("  %s view: grid hash %08x after %d steps\n", view_of(kind)->name, a, TEST_STEPS);
    }
    return failures;
}

/* Z from the default: wide first (zoom out), then close, then back */
static int32_t test_zoom_cycles_default_wide_close(void) {
    int32_t failures = 0;
    Scene s;
    scene_init(&s, 1, VIEW_TOPDOWN, 16);
    Input in = { 0 };
    in.pressed[ACT_ZOOM] = true;
    scene_apply_input(&s, &in);
    CHECK(fabsf(s.camera.cells_per_metre - 8) < 1e-3f, "first Z zooms out to 8 cells/m");
    scene_apply_input(&s, &in);
    CHECK(fabsf(s.camera.cells_per_metre - 32) < 1e-3f, "second Z zooms in to 32");
    scene_apply_input(&s, &in);
    CHECK(fabsf(s.camera.cells_per_metre - 16) < 1e-3f, "third Z is back at the default");
    return failures;
}

static uint32_t scene_hash_after(const Settings *st, ViewKind view, int32_t steps) {
    Scene s;
    scene_init(&s, st->seed, view, st->cells_per_metre);
    ViewOut out;
    if (!view_out_init(&out, st->fb_w / st->cell_w, st->fb_h / st->cell_h)) {
        return 0;
    }
    Input in = { 0 };
    for (int32_t i = 0; i < steps; i++) {
        scene_script(&in, s.world.step);
        scene_apply_input(&s, &in);
        scene_step(&s);
    }
    scene_draw(&s, 0.5f, &out);
    const Vec3 p = s.world.ents[s.marker].pos;
    bool nan = isnan(p.x) || isnan(p.y) || isnan(p.z);
    uint32_t h = nan ? 0 : grid_hash(&out.world) ^ (grid_hash(&out.fine) * 31u);
    view_out_free(&out);
    return h;
}
