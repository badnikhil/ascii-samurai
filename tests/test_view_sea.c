/* the sea and the relief of the island in both views */
#include "check.h"

#include <math.h>

#include "hash.h"
#include "scene.h"
#include "view.h"
#include "view_grounds.h"
#include "view_side.h"

#define SCREEN_COLS 80
#define SCREEN_ROWS 60
#define CPM 8.0f
#define ROWS_PER_M (CPM / CELL_ASPECT)
#define SHORE_M 62.0f /* where the test beaches meet the sea */
#define BEACH_SLOPE 0.5f
#define SPOTS 40

static void beach(Sim *sim, Vec2 rise);
static void look_at_her_at(Scene *scene, Vec3 at, float cells_per_metre);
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
    CHECK_INT(out.world.flags[56 + (surface + 4) * out.world.cols], CELL_SOLID); /* no sky */
    CHECK(!is_glyph(cell_at(&out.world, 30, surface), '~'));
    view_out_free(&out);
}

/* Midnight without a moon on the island, looking at the sky from forty places on land, on shores
 * and in the sea: whatever lies under the highest thing of a column is solid, so no star shines
 * through a hill or in the water. Only a land surface line has the sky in its own cell. */
TEST(side_stars_never_show_through_land_or_sea) {
    static Scene scene;
    const SceneConfig config = { scene_find("island"), { .seed = 7 }, VIEW_SIDE, CPM };
    REQUIRE(scene_init(&scene, &config));
    scene_start_at(&scene, 172, 0);
    ViewOut out;
    REQUIRE(view_out_init(&out, SCREEN_COLS, SCREEN_ROWS));
    const Terrain *t = &scene.sim.terrain;
    int32_t see_through = 0, waves = 0, stars = 0;
    for (int32_t spot = 0; spot < SPOTS; spot++) {
        float x_m = hash_unit(spot, 2, 0) * t->last_x_m, y_m = hash_unit(spot, 3, 0) * t->last_y_m;
        Vec3 at = { x_m, y_m, fmaxf(terrain_height(t, x_m, y_m), -1) }; /* in the sea: afloat */
        look_at_her_at(&scene, at, CPM);
        scene_draw(&scene, 1, &out);
        for (int32_t col = 0; col < out.world.cols; col++) {
            int32_t row = 0;
            while (row < out.world.rows && cell_at(&out.world, col, row).glyph == GLYPH_NONE) {
                row++;
            }
            bool wave = row < out.world.rows && is_glyph(cell_at(&out.world, col, row), '~');
            waves += wave;
            for (int32_t below = wave ? row : row + 1; below < out.world.rows; below++) {
                see_through += !(out.world.flags[col + below * out.world.cols] & CELL_SOLID);
            }
        }
        for (int32_t i = 0; i < out.sky.cols * out.sky.rows; i++) {
            stars += out.sky.cells[i].glyph != GLYPH_NONE;
        }
    }
    CHECK_INT(see_through, 0);
    CHECK(waves > 5 * SCREEN_COLS);
    CHECK(stars > 1000);
    view_out_free(&out);
    scene_shutdown(&scene);
}

/* rock where it is steep, whichever way it faces; sand beside the water; earth above */
TEST(topdown_ground_shows_rock_on_steep_slopes_and_sand_by_the_sea) {
    static Sim sim;
    ViewOut out;
    REQUIRE(view_out_init(&out, SCREEN_COLS, SCREEN_ROWS));
    static const struct {
        Vec2 rise;
        Vec2 from_shore_m;
        char light, dark;
        bool sand;
    } SPOTS_SEEN[] = {
        { { 0.8f, 0 }, { 20, 0 }, '#', '%', false }, { { -0.8f, 0 }, { -20, 0 }, '#', '%', false },
        { { 0, 0.8f }, { 0, 20 }, '#', '%', false }, { { 0.3f, 0 }, { 20, 0 }, ':', '.', false },
        { { 0.1f, 0 }, { 6, 0 }, ':', '.', true },
    };
    for (int32_t i = 0; i < 5; i++) {
        beach(&sim, SPOTS_SEEN[i].rise);
        Vec3 at = { SHORE_M + SPOTS_SEEN[i].from_shore_m.x, SHORE_M + SPOTS_SEEN[i].from_shore_m.y,
                    0 };
        at.z = terrain_height(&sim.terrain, at.x, at.y);
        const Camera camera = { at, at, CPM };
        view_draw(VIEW_TOPDOWN,
                  &(ViewScene){ .sim = &sim, .camera = &camera, .alpha = 1, .focus = at }, &out);
        Cell cell = cell_at(&out.world, 40, 30);
        CHECK(is_glyph(cell, SPOTS_SEEN[i].light) || is_glyph(cell, SPOTS_SEEN[i].dark));
        CHECK_INT(cell.r > cell.g && !is_glyph(cell, '#') && !is_glyph(cell, '%'),
                  SPOTS_SEEN[i].sand);
    }
    view_out_free(&out);
}

/* the map draws the streams that the ground pass alone would miss */
TEST(map_shows_the_streams) {
    static Scene scene;
    const SceneConfig config = { scene_find("island"), { .seed = 7 }, VIEW_TOPDOWN, CPM };
    REQUIRE(scene_init(&scene, &config));
    ViewOut with, without;
    REQUIRE(view_out_init(&with, SCREEN_COLS, SCREEN_ROWS));
    REQUIRE(view_out_init(&without, SCREEN_COLS, SCREEN_ROWS));
    scene.map = true;
    scene_draw(&scene, 1, &with);
    uint16_t *catchment = scene.sim.terrain.catchment;
    scene.sim.terrain.catchment = NULL;
    scene_draw(&scene, 1, &without);
    scene.sim.terrain.catchment = catchment;
    int32_t streams = 0, others = 0;
    for (int32_t i = 0; i < with.world.cols * with.world.rows; i++) {
        bool changed = with.world.cells[i].glyph != without.world.cells[i].glyph;
        streams += changed && is_glyph(with.world.cells[i], '~');
        others += changed && !is_glyph(with.world.cells[i], '~');
    }
    CHECK(streams > 40);
    CHECK_INT(others, 0);
    view_out_free(&with);
    view_out_free(&without);
    scene_shutdown(&scene);
}

/* wherever she stands on the island, and on the map: no cell of the top-down view stays empty */
TEST(topdown_island_has_no_holes) {
    static Scene scene;
    const SceneConfig config = { scene_find("island"), { .seed = 7 }, VIEW_TOPDOWN, CPM };
    REQUIRE(scene_init(&scene, &config));
    ViewOut out;
    REQUIRE(view_out_init(&out, SCREEN_COLS, SCREEN_ROWS));
    const Terrain *t = &scene.sim.terrain;
    int32_t holes = 0;
    for (int32_t spot = 0; spot <= SPOTS; spot++) {
        float x_m = hash_unit(spot, 0, 0) * t->last_x_m, y_m = hash_unit(spot, 1, 0) * t->last_y_m;
        Vec3 at = { x_m, y_m, terrain_height(t, x_m, y_m) };
        float cells_per_metre = (float)(8 << spot % 3);
        look_at_her_at(&scene, at, cells_per_metre);
        scene.map = spot == SPOTS;
        scene_draw(&scene, 1, &out);
        for (int32_t i = 0; i < out.world.cols * out.world.rows; i++) {
            int32_t fine_cell = i / out.world.cols * 2 * out.fine.cols + i % out.world.cols * 2;
            bool covered = out.fine.depth_m[fine_cell] < DEPTH_FAR_M; /* by a figure or by her */
            holes += out.world.cells[i].glyph == GLYPH_NONE && !covered;
        }
    }
    CHECK_INT(holes, 0);
    view_out_free(&out);
    scene_shutdown(&scene);
}

/* the far sea is there where the world has one, and the view from above has no sky */
TEST(side_view_looks_out_on_the_sea_of_an_island_and_on_none_elsewhere) {
    static Sim sim;
    beach(&sim, (Vec2){ BEACH_SLOPE, 0 });
    ViewOut out;
    REQUIRE(view_out_init(&out, SCREEN_COLS, SCREEN_ROWS));
    const Camera camera = { { 80, 40, 9 }, { 80, 40, 9 }, CPM };
    const ViewScene scene = { .sim = &sim, .camera = &camera, .alpha = 1, .focus = { 80, 40, 9 } };
    view_draw(VIEW_SIDE, &scene, &out);
    CHECK(out.air.sea);
    const Rgbf east = out.air.far_land[SKY_AIR_COLS - 1]; /* the beach rises there */
    CHECK(east.r < east.g);
    CHECK_NEAR(out.air.horizon * SCREEN_ROWS, floorf((SCREEN_ROWS + 1) * HORIZON_FRACTION), 1e-3f);
    sim.terrain.sea_level_m = TERRAIN_NO_SEA;
    view_draw(VIEW_SIDE, &scene, &out);
    CHECK(!out.air.sea);
    view_draw(VIEW_TOPDOWN, &scene, &out);
    CHECK_NEAR(out.air.horizon, 0, 0.0);
    view_out_free(&out);
    sim_shutdown(&sim);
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

static void look_at_her_at(Scene *scene, Vec3 at, float cells_per_metre) {
    Entity *marker = &scene->sim.world.ents[scene->marker];
    marker->pos = marker->prev = at;
    scene->camera.cells_per_metre = cells_per_metre;
    camera_come_to_rest(&scene->camera, scene->view, at.z);
}

static Cell cell_at(const Grid *g, int32_t col, int32_t row) {
    return g->cells[col + row * g->cols];
}

static bool is_glyph(Cell cell, char glyph) {
    return cell.glyph == cell_of(glyph, (Rgb){ 0 }).glyph;
}
