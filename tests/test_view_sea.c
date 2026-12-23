/* the sea and the relief of the island in both views */
#include "check.h"

#include <math.h>
#include <string.h>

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
static bool is_water(Cell cell);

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
        wrong += is_water(cell_at(&out.world, 7, row)) != sea;
        wrong += sea && fabsf(depth_m - water_y_m) > 1e-3f;
    }
    CHECK_INT(wrong, 0);
    const CellPos size = { SCREEN_COLS, 2 };
    CHECK(mean_paper(&out.world, (CellPos){ 0, 32 }, size).g >
          1.3f * mean_paper(&out.world, (CellPos){ 0, 58 }, size).g); /* darker with depth */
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
    CHECK(is_water(cell_at(&out.world, 56, surface + 1)));
    CHECK(is_water(cell_at(&out.world, 56, surface + 3)));
    CHECK(!is_water(cell_at(&out.world, 56, surface + 5)));
    int32_t bed = 0; /* the row of the line, in the middle of that column */
    while (out.fine.cells[113 + bed * out.fine.cols].glyph == GLYPH_NONE) {
        bed++;
    }
    CHECK_NEAR((float)(bed + 1), (float)(surface + 4) * FINE_SCALE + 0.25f, 0.5);
    CHECK(!is_glyph(cell_at(&out.world, 30, surface), '~'));
    view_out_free(&out);
}

/* the bed rises to the north, but stays under water: behind the cut only its surface shows */
TEST(side_sea_hides_the_bed_behind_the_cut) {
    static Sim sim;
    beach(&sim, (Vec2){ -BEACH_SLOPE, 0.01f });
    ViewOut out;
    REQUIRE(view_out_init(&out, SCREEN_COLS, SCREEN_ROWS));
    const Vec3 shore = { SHORE_M, 40, 0 };
    const Camera camera = { shore, shore, CPM };
    view_draw(VIEW_SIDE, &(ViewScene){ .sim = &sim, .camera = &camera, .alpha = 1, .focus = shore },
              &out);
    const int32_t surface = 43; /* 0.72 of 61 rows */
    for (int32_t col = 56; col < SCREEN_COLS; col++) {
        CHECK_INT(cell_at(&out.world, col, surface - 1).glyph, GLYPH_NONE);
        CHECK(is_glyph(cell_at(&out.world, col, surface), '~'));
        CHECK(is_water(cell_at(&out.world, col, surface + 1)));
    }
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
        GroundMaterial material;
    } SPOTS_SEEN[] = {
        { { 0.8f, 0 }, { 20, 0 }, GROUND_ROCK },  { { -0.8f, 0 }, { -20, 0 }, GROUND_ROCK },
        { { 0, 0.8f }, { 0, 20 }, GROUND_ROCK },  { { 0, -0.8f }, { 0, -20 }, GROUND_ROCK },
        { { 0.3f, 0 }, { 20, 0 }, GROUND_EARTH }, { { 0.1f, 0 }, { 6, 0 }, GROUND_SAND },
    };
    float light[GROUND_MATERIALS] = { 0 };
    for (int32_t i = 0; i < 6; i++) {
        beach(&sim, SPOTS_SEEN[i].rise);
        Vec3 at = { SHORE_M + SPOTS_SEEN[i].from_shore_m.x, SHORE_M + SPOTS_SEEN[i].from_shore_m.y,
                    0 };
        at.z = terrain_height(&sim.terrain, at.x, at.y);
        const Camera camera = { at, at, 32 };
        view_draw(VIEW_TOPDOWN,
                  &(ViewScene){ .sim = &sim, .camera = &camera, .alpha = 1, .focus = at }, &out);
        const Rgbf paper = mean_paper(&out.world, (CellPos){ 32, 26 }, (CellPos){ 16, 8 });
        const bool is_grey = fabsf(paper.r / paper.b - 1) < 0.15f;
        CHECK_INT(is_grey, SPOTS_SEEN[i].material == GROUND_ROCK);
        light[SPOTS_SEEN[i].material] = rgbf_luminance(paper);
    }
    CHECK(light[GROUND_SAND] > 1.2f * light[GROUND_EARTH]); /* though the slope faces the light */
    view_out_free(&out);
}

/* The sea lives: from one step to the next hardly a cell changes, within two seconds many do, and
 * the ground beyond the reach of the waves never does. */
TEST(topdown_sea_moves_gently_and_the_land_stands_still) {
    static Sim sim;
    beach(&sim, (Vec2){ 0, 0.2f });
    const Vec3 shore = { 40, SHORE_M, 0 };
    const Camera camera = { shore, shore, CPM };
    const ViewScene scene = { .sim = &sim, .camera = &camera, .alpha = 1, .focus = shore };
    ViewOut first, later;
    REQUIRE(view_out_init(&first, SCREEN_COLS, SCREEN_ROWS));
    REQUIRE(view_out_init(&later, SCREEN_COLS, SCREEN_ROWS));
    /* the waves begin anew every 64 s: the last picture comes right before the first */
    static const uint32_t STEPS[] = { 1, 120, 64 * SIM_HZ - 1 };
    int32_t sea[3] = { 0 }, land = 0;
    view_draw(VIEW_TOPDOWN, &scene, &first);
    for (int32_t i = 0; i < 3; i++) {
        sim.clock.step += STEPS[i];
        view_draw(VIEW_TOPDOWN, &scene, &later);
        sim.clock.step -= STEPS[i];
        for (int32_t cell = 0; cell < SCREEN_ROWS * first.world.cols; cell++) {
            const Cell a = first.world.cells[cell], b = later.world.cells[cell];
            const bool changed = memcmp(&a, &b, sizeof a) != 0;
            const int32_t row = cell / first.world.cols;
            land += row < 28 && changed; /* 0.1 m and more above the sea */
            sea[i] += row >= 32 && changed;
        }
    }
    const int32_t sea_cells = 28 * first.world.cols;
    CHECK_INT(land, 0);
    CHECK(sea[0] > 0 && sea[0] < sea_cells / 20);
    CHECK(sea[1] > sea_cells / 5);
    CHECK(sea[2] > 0 && sea[2] < sea_cells / 20);
    view_out_free(&first);
    view_out_free(&later);
}

/* The sea falls by half a metre per metre: 0.022 m of foam, surf to 0.05 m, a bright edge to 0.1 m.
 * At 64 cells per metre a row is 1/64 m of depth, so all three are seen, in this order. */
TEST(topdown_water_is_edged_with_foam_surf_and_shallows) {
    static Sim sim;
    beach(&sim, (Vec2){ 0, BEACH_SLOPE });
    ViewOut out;
    REQUIRE(view_out_init(&out, SCREEN_COLS, SCREEN_ROWS));
    const Vec3 shore = { 40, SHORE_M, 0 };
    const Camera camera = { shore, shore, 64 };
    view_draw(VIEW_TOPDOWN,
              &(ViewScene){ .sim = &sim, .camera = &camera, .alpha = 1, .focus = shore }, &out);
    enum { FOAM, SURF, SHALLOWS, DEEPER, ZONES };
    int32_t out_of_order = 0, seen[ZONES] = { 0 };
    for (int32_t col = 0; col < SCREEN_COLS; col++) {
        int32_t zone_before = FOAM, row = 0;
        while (!is_water(cell_at(&out.world, col, row))) {
            row++;
        }
        for (; row < SCREEN_ROWS; row++) {
            const Cell cell = cell_at(&out.world, col, row);
            const bool is_pale = paper_of(&out.world, col + row * out.world.cols).g > 0.0085f;
            const int32_t zone = !is_pale               ? DEEPER
                                 : !is_glyph(cell, '~') ? SHALLOWS
                                 : cell.r < 200         ? SURF
                                                        : FOAM;
            out_of_order += zone < zone_before || zone > zone_before + 1;
            zone_before = zone;
            seen[zone]++;
        }
    }
    CHECK_INT(out_of_order, 0);
    CHECK_NEAR((float)seen[FOAM] / SCREEN_COLS, 0.022 * 64, 1); /* rows */
    CHECK_NEAR((float)seen[SURF] / SCREEN_COLS, 0.028 * 64, 1);
    CHECK_NEAR((float)seen[SHALLOWS] / SCREEN_COLS, 0.05 * 64, 1);
    view_out_free(&out);
}

/* the edge of the water moves up and down the beach by 0.04 m of height, both ways of the shore */
TEST(topdown_sea_washes_up_the_sand_and_back) {
    static Sim sim;
    beach(&sim, (Vec2){ 0, 0.1f }); /* 0.04 m of height are 0.4 m of beach, or 12.8 rows */
    ViewOut out;
    REQUIRE(view_out_init(&out, SCREEN_COLS, SCREEN_ROWS));
    const Vec3 shore = { 40, SHORE_M, 0 };
    const Camera camera = { shore, shore, 64 };
    int32_t highest = SCREEN_ROWS, lowest = 0;
    for (int32_t i = 0; i < 16; i++) { /* 8 s are one wave */
        sim.clock.step = (uint32_t)i * SIM_HZ / 2;
        view_draw(VIEW_TOPDOWN,
                  &(ViewScene){ .sim = &sim, .camera = &camera, .alpha = 1, .focus = shore }, &out);
        int32_t row = SCREEN_ROWS - 1;
        while (row > 0 && is_water(cell_at(&out.world, 40, row))) {
            row--;
        }
        highest = row < highest ? row : highest;
        lowest = row > lowest ? row : lowest;
    }
    sim.clock.step = 0;
    CHECK_NEAR(highest, 30 - 13, 3);
    CHECK_NEAR(lowest, 30 + 13, 3);
    view_out_free(&out);
}

/* in the cut of a beach the sand is dry above the water table and dark and wet below it */
TEST(side_sand_is_wet_below_the_water_table) {
    static Sim sim;
    beach(&sim, (Vec2){ 0.02f, 0 }); /* 1 m above the sea 50 m east of the shore */
    ViewOut out;
    REQUIRE(view_out_init(&out, SCREEN_COLS, SCREEN_ROWS));
    const Vec3 at = { SHORE_M + 50, 40, 1 };
    const Camera camera = { at, at, 32 };
    view_draw(VIEW_SIDE, &(ViewScene){ .sim = &sim, .camera = &camera, .alpha = 1, .focus = at },
              &out);
    /* the surface is the upper edge of row 43, and 16 rows are a metre */
    const CellPos size = { SCREEN_COLS, 2 };
    const Rgbf dry = mean_paper(&out.world, (CellPos){ 0, 45 }, size);
    const Rgbf wet = mean_paper(&out.world, (CellPos){ 0, 59 }, size);
    CHECK_REL(dry.r / dry.b, 0.0130 / 0.0046, 0.1);
    CHECK_REL(wet.r / wet.b, 0.0044 / 0.0030, 0.1);
    view_out_free(&out);
}

/* While the zoom glides the cells lie beside whole cells of the world. From above: the sheet's
 * heights are those of the places the columns show. From the side: a wall behind the cut, 1 m high
 * at x = 61.5, begins in the column that shows that place. */
TEST(ground_stays_in_its_place_while_the_zoom_glides) {
    static Sim sim;
    ground_level(&sim, 0);
    Terrain *t = &sim.terrain;
    for (int32_t i = 0; i < t->posts_x * t->posts_y; i++) {
        t->height[i] = i % t->posts_x >= 62 && i / t->posts_x >= 50 ? 2 : 0;
    }
    terrain_update_height_bounds(t);
    ViewOut out;
    REQUIRE(view_out_init(&out, SCREEN_COLS, SCREEN_ROWS));
    for (int32_t i = 0; i < 24; i++) {
        const Vec3 at = { 60 + 0.09f * (float)(i % 5), 45, 0 };
        const Camera camera = { at, at, 9 + 0.29f * (float)i }, after_zoom = { at, at, 8 };
        const ViewScene scene = { .sim = &sim, .camera = &camera, .alpha = 1, .focus = at };
        const ViewFrame top = view_frame_gliding(VIEW_TOPDOWN, &scene, &after_zoom, &out.world);
        view_draw_gliding(VIEW_TOPDOWN, &scene, &after_zoom, &out);
        const int32_t row = 0; /* north of the wall's foot */
        const float y = top.origin.y - 0.5f / top.rpm;
        for (int32_t col = 0; col < top.cols; col++) {
            const int32_t cell =
                ground_sheet_index(&out.ground_sheet, top.origin_col + col, top.origin_row + row);
            /* only every other column is worked out; the ones between them are blended, which
             * rounds off the foot and the top of the wall, which climbs 2 m in a metre */
            CHECK_NEAR(out.ground_sheet.height_m[cell],
                       terrain_height(t, view_column_x(&top, col), y), 1.01f * top.m_per_col);
        }
        const ViewFrame side = view_frame_gliding(VIEW_SIDE, &scene, &after_zoom, &out.world);
        view_draw_gliding(VIEW_SIDE, &scene, &after_zoom, &out);
        const int32_t half_way_up = floor_to_i32(view_project(&side, (Vec3){ 0, 0, 1 }).row + 0.5f);
        int32_t col = 0;
        while (col < side.cols && out.world.depth_m[col + half_way_up * out.world.cols] > 60) {
            col++;
        }
        const float slack_m = 0.75f / (side.rpm * 2); /* the wall climbs 2 m in a metre */
        CHECK_NEAR(view_column_x(&side, col), 61.5f + 0.5f * side.m_per_col,
                   0.5f * side.m_per_col + slack_m);
    }
    view_out_free(&out);
}

/* Streams right up to all four edges: nothing is read outside the ground (the sanitizers would
 * tell). And the streams are read again when others take their place. */
TEST(topdown_streams_reach_the_edges_and_change_with_their_catchments) {
    static Sim sim;
    ground_level(&sim, 5);
    Terrain *t = &sim.terrain;
    REQUIRE(t->catchment || terrain_add_catchments(t));
    for (int32_t i = 0; i < t->posts_x * t->posts_y; i++) {
        t->catchment[i] = (uint16_t)(100 * CATCHMENT_STEPS_PER_M);
    }
    ViewOut out;
    REQUIRE(view_out_init(&out, SCREEN_COLS, SCREEN_ROWS));
    for (int32_t corner = 0; corner < 4; corner++) {
        const Vec3 at = { corner % 2 ? t->last_x_m : 0, corner / 2 ? t->last_y_m : 0, 5 };
        const Camera camera = { at, at, CPM };
        const ViewScene scene = { .sim = &sim, .camera = &camera, .alpha = 1, .focus = at };
        view_draw(VIEW_TOPDOWN, &scene, &out);
        const Rgbf bed = mean_paper(&out.world, (CellPos){ 0, 0 }, (CellPos){ 80, 60 });
        CHECK_REL(bed.r, bed.b, 0.1); /* grey pebbles everywhere */
        uint16_t *streams = t->catchment;
        t->catchment = NULL;
        view_draw(VIEW_TOPDOWN, &scene, &out);
        t->catchment = streams;
        const Rgbf earth = mean_paper(&out.world, (CellPos){ 0, 0 }, (CellPos){ 80, 60 });
        CHECK(earth.r > 2 * earth.b);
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
    int32_t streams = 0, others = 0, bare = 0;
    for (int32_t i = 0; i < with.world.cols * with.world.rows; i++) {
        bool changed = with.world.cells[i].glyph != without.world.cells[i].glyph;
        streams += changed && is_glyph(with.world.cells[i], '~');
        others += changed && !is_glyph(with.world.cells[i], '~');
        bare += !(with.world.flags[i] & CELL_PAPER); /* a hole in the colour of the land */
    }
    CHECK(streams > 40);
    CHECK_INT(others, 0);
    CHECK_INT(bare, 3 * 5);             /* the mark where she is */
    scene.sim.clock.step += 2 * SIM_HZ; /* no waves on a map */
    scene_draw(&scene, 1, &without);
    const size_t cells = (size_t)(with.world.cols * with.world.rows);
    CHECK_INT(memcmp(with.world.cells, without.world.cells, cells * sizeof(Cell)), 0);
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

/* bluer than any rock; the foam is nearly white */
static bool is_water(Cell cell) {
    return 8 * cell.b > 9 * cell.r;
}
