/* the sea and the relief of the island in both views */
#include "check.h"

#include <math.h>

#include "hash.h"
#include "scene.h"
#include "view.h"
#include "view_grounds.h"

#define SCREEN_COLS 80
#define SCREEN_ROWS 60
#define CPM 8.0f
#define ROWS_PER_M (CPM / CELL_ASPECT)
#define SHORE_M 62.0f /* where the test beaches meet the sea */
#define BEACH_SLOPE 0.5f
#define SPOTS 40

static void beach(Sim *sim, Vec2 rise);
static Cell cell_at(const Grid *g, int32_t col, int32_t row);
static bool is_glyph(Cell cell, char glyph);

/* The land rises to the north from the shore at y = 62; the camera looks at the shore, the middle
 * of row 30's top edge. South of it lies the sea: level, so its rows are its metres. */
TEST(topdown_ground_below_the_sea_level_shows_level_water) {
    static Sim sim;
    beach(&sim, (Vec2){ 0, BEACH_SLOPE });
    ViewOut out;
    REQUIRE(view_out_init(&out, SCREEN_COLS, SCREEN_ROWS));
    const Vec3 shore = { 40, SHORE_M, 0 };
    const Camera camera = { shore, shore, CPM };
    view_draw(VIEW_TOPDOWN,
              &(ViewScene){ .sim = &sim, .camera = &camera, .alpha = 1, .focus = shore }, &out);
    int32_t wrong = 0;
    for (int32_t row = 0; row < SCREEN_ROWS; row++) {
        float depth_m = out.world.depth_m[7 + row * out.world.cols];
        float water_y_m = SHORE_M - ((float)row - 30 + 0.5f) / ROWS_PER_M;
        bool sea = row >= 30;
        wrong += is_glyph(cell_at(&out.world, 7, row), '~') != sea;
        wrong += sea && fabsf(depth_m - water_y_m) > 1e-3f;
    }
    CHECK_INT(wrong, 0);
    CHECK(cell_at(&out.world, 7, 32).g > cell_at(&out.world, 7, 58).g); /* darker with depth */
    view_out_free(&out);
}

/* The bed falls to the east by half a metre per metre and meets the surface at x = 62, column 40.
 * Two metres in, at column 56, it lies 1 m or 4 rows down. */
TEST(side_sea_fills_from_its_surface_down_to_the_bed) {
    static Sim sim;
    beach(&sim, (Vec2){ -BEACH_SLOPE, 0 });
    ViewOut out;
    REQUIRE(view_out_init(&out, SCREEN_COLS, SCREEN_ROWS));
    const Vec3 shore = { SHORE_M, 40, 0 };
    const Camera camera = { shore, shore, CPM };
    view_draw(VIEW_SIDE, &(ViewScene){ .sim = &sim, .camera = &camera, .alpha = 1, .focus = shore },
              &out);
    int32_t surface = 0;
    while (cell_at(&out.world, 56, surface).glyph == GLYPH_NONE) {
        surface++;
    }
    CHECK(is_glyph(cell_at(&out.world, 56, surface), '~'));
    CHECK(is_glyph(cell_at(&out.world, 79, surface), '~'));
    CHECK(is_glyph(cell_at(&out.world, 56, surface + 3), '-'));
    CHECK(is_glyph(cell_at(&out.world, 56, surface + 4), '\\'));
    CHECK(!is_glyph(cell_at(&out.world, 30, surface), '~'));
    view_out_free(&out);
}

/* wherever she stands on the island, and on the map: no cell of the top-down view stays empty */
TEST(topdown_island_has_no_holes) {
    static Scene scene;
    const SimConfig config = { .seed = 7, .ground = SIM_GROUND_ISLAND };
    REQUIRE(scene_init(&scene, &config, VIEW_TOPDOWN, CPM));
    ViewOut out;
    REQUIRE(view_out_init(&out, SCREEN_COLS, SCREEN_ROWS));
    const Terrain *t = &scene.sim.terrain;
    int32_t holes = 0;
    for (int32_t spot = 0; spot <= SPOTS; spot++) {
        float x_m = hash_unit(spot, 0, 0) * t->last_x_m, y_m = hash_unit(spot, 1, 0) * t->last_y_m;
        Vec3 at = { x_m, y_m, terrain_height(t, x_m, y_m) };
        float cells_per_metre = (float)(8 << spot % 3);
        scene.camera = (Camera){ at, at, cells_per_metre };
        scene.sim.world.ents[scene.marker].pos = scene.sim.world.ents[scene.marker].prev = at;
        scene.map = spot == SPOTS;
        scene_draw(&scene, 1, &out);
        for (int32_t i = 0; i < out.world.cols * out.world.rows; i++) {
            bool covered =
                out.fine.cells[i / out.world.cols * 2 * out.fine.cols + i % out.world.cols * 2]
                    .glyph != GLYPH_NONE;
            holes += out.world.cells[i].glyph == GLYPH_NONE && !covered;
        }
    }
    CHECK_INT(holes, 0);
    view_out_free(&out);
    scene_shutdown(&scene);
}

/* z = 0 along x = 62 or y = 62, rising by `rise` metres per metre */
static void beach(Sim *sim, Vec2 rise) {
    ground_level(sim, 0);
    Terrain *t = &sim->terrain;
    for (int32_t i = 0; i < t->posts_x * t->posts_y; i++) {
        t->height[i] = rise.x * ((float)(i % t->posts_x) - SHORE_M) +
                       rise.y * ((float)(i / t->posts_x) - SHORE_M);
    }
    t->sea_level_m = 0;
    terrain_update_height_bounds(t);
}

static Cell cell_at(const Grid *g, int32_t col, int32_t row) {
    return g->cells[col + row * g->cols];
}

static bool is_glyph(Cell cell, char glyph) {
    return cell.glyph == cell_of(glyph, (Rgb){ 0 }).glyph;
}
