/* the wind arrows in both views, over level ground, and the key that shows them */
#include "check.h"

#include "scene.h"
#include "view_grounds.h"
#include "wind_draw.h"

#define COLS 160
#define ROWS 90
#define CPM 16.0f
#define SEED 7u

typedef struct {
    WindField wind;
    ViewOut out;
} Picture;

static bool picture_setup(Picture *fixture);
static void picture_teardown(Picture *fixture);
static ViewFrame draw_wind(Picture *picture, ViewKind kind, Vec2 mean_mps);
static ViewFrame draw_wind_over(Picture *picture, ViewKind kind, const Sim *sim, Vec2 mean_mps);
static int32_t count_glyph(const Grid *g, char glyph);
static Rgb average_ink(const Grid *g);
static bool ink_near(const Grid *g, ScreenPos at);
static int32_t ink_in_rows(const Grid *g, int32_t first_row, int32_t last_row);

FIXTURE(Picture, picture_setup, picture_teardown)

TEST_F(Picture, arrows_point_downwind_from_above) {
    const Grid *world = &fixture->out.world;
    draw_wind(fixture, VIEW_TOPDOWN, (Vec2){ -8, 0 });
    CHECK(count_glyph(world, '<') > 40); /* about 10 m x 11 m of them on screen */
    CHECK_INT(count_glyph(world, '>') + count_glyph(world, '^') + count_glyph(world, 'v'), 0);
    draw_wind(fixture, VIEW_TOPDOWN, (Vec2){ 0, 8 });
    CHECK(count_glyph(world, '^') > 40);
    CHECK_INT(count_glyph(world, 'v') + count_glyph(world, '<') + count_glyph(world, '>'), 0);
}

TEST_F(Picture, arrows_point_downwind_from_the_side) {
    const Grid *world = &fixture->out.world;
    draw_wind(fixture, VIEW_SIDE, (Vec2){ 8, 0 });
    CHECK(count_glyph(world, '>') > 30); /* 5 heights, one per metre */
    CHECK_INT(count_glyph(world, '<'), 0);
}

/* wind along the line of sight has no length on screen */
TEST_F(Picture, wind_along_the_line_of_sight_is_x_or_o_from_the_side) {
    const Grid *world = &fixture->out.world;
    draw_wind(fixture, VIEW_SIDE, (Vec2){ 0, 8 });
    CHECK(count_glyph(world, 'x') > 0); /* away from us, to the north */
    CHECK_INT(count_glyph(world, 'o'), 0);
    draw_wind(fixture, VIEW_SIDE, (Vec2){ 0, -8 });
    CHECK(count_glyph(world, 'o') > 0);
    CHECK_INT(count_glyph(world, 'x'), 0);
}

TEST_F(Picture, light_air_is_blue_and_a_gale_is_red) {
    draw_wind(fixture, VIEW_TOPDOWN, (Vec2){ 1, 0 });
    Rgb calm = average_ink(&fixture->out.world);
    draw_wind(fixture, VIEW_TOPDOWN, (Vec2){ 25, 0 });
    Rgb gale = average_ink(&fixture->out.world);
    CHECK(calm.b > calm.r + 50);
    CHECK(gale.r > gale.b + 100);
}

/* on a plain 3 m high the arrows lie on it and still fill the screen from top to bottom */
TEST_F(Picture, arrows_stand_on_high_ground) {
    static Sim plain;
    ground_level(&plain, 3);
    const Grid *world = &fixture->out.world;
    ViewFrame frame = draw_wind_over(fixture, VIEW_SIDE, &plain, (Vec2){ 8, 0 });
    int32_t lowest = floor_to_i32(view_project(&frame, (Vec3){ 20, 20, 3.5f }).row);
    CHECK(ink_in_rows(world, lowest, lowest) > 0);
    CHECK_INT(ink_in_rows(world, lowest + 1, ROWS), 0);
    frame = draw_wind_over(fixture, VIEW_TOPDOWN, &plain, (Vec2){ 8, 0 });
    CHECK(ink_in_rows(world, 0, 8) > 0);
    CHECK(ink_in_rows(world, ROWS - 9, ROWS - 1) > 0);
    CHECK(ink_near(world, view_project(&frame, (Vec3){ 20, 20, 3.3f })));
}

/* the shaft lengths at 7 m and 0.5 m: log(7 / 0.03) / log(0.5 / 0.03) = 1.94, in whole cells */
TEST_F(Picture, arrows_grow_with_height_from_the_side) {
    ViewFrame frame = draw_wind(fixture, VIEW_SIDE, (Vec2){ 8, 0 });
    int32_t high_row = floor_to_i32(view_project(&frame, (Vec3){ 20, 20, 7 }).row);
    int32_t low_row = floor_to_i32(view_project(&frame, (Vec3){ 20, 20, 0.5f }).row);
    int32_t high = ink_in_rows(&fixture->out.world, high_row, high_row);
    int32_t low = ink_in_rows(&fixture->out.world, low_row, low_row);
    CHECK_NEAR((double)high / low, 1.94, 0.35);
}

TEST(f2_shows_the_arrows_and_hides_them_again) {
    Scene scene;
    ViewOut out;
    Input idle = input_neutral(), f2 = input_neutral();
    f2.pressed[ACT_DEBUG_WIND] = true;
    REQUIRE(scene_init(&scene, &(SimConfig){ .seed = SEED }, VIEW_SIDE, CPM));
    if (CHECK(view_out_init(&out, COLS, ROWS))) {
        const int32_t sky_rows = 45; /* above her head and the horizon */
        scene_step(&scene, &idle);
        scene_draw(&scene, 1, &out);
        CHECK_INT(ink_in_rows(&out.world, 0, sky_rows), 0);
        scene_step(&scene, &f2);
        scene_draw(&scene, 1, &out);
        CHECK(ink_in_rows(&out.world, 0, sky_rows) > 0);
        scene_step(&scene, &f2);
        scene_draw(&scene, 1, &out);
        CHECK_INT(ink_in_rows(&out.world, 0, sky_rows), 0);
    }
    view_out_free(&out);
    scene_shutdown(&scene);
}

static bool picture_setup(Picture *fixture) {
    return view_out_init(&fixture->out, COLS, ROWS);
}

static void picture_teardown(Picture *fixture) {
    view_out_free(&fixture->out);
}

static ViewFrame draw_wind(Picture *picture, ViewKind kind, Vec2 mean_mps) {
    return draw_wind_over(picture, kind, level_ground(), mean_mps);
}

/* nothing but the wind, held at mean_mps, around (20, 20) */
static ViewFrame draw_wind_over(Picture *picture, ViewKind kind, const Sim *sim, Vec2 mean_mps) {
    const float ground_m = terrain_height(&sim->terrain, 20, 20);
    const Vec3 look_at = { 20, 20, ground_m };
    Camera camera = { look_at, look_at, CPM };
    ViewScene scene = { sim, &camera, 1.0f, look_at, NULL, 0 };
    ViewOut *out = &picture->out;
    ViewFrame frame = view_frame_make(kind, &scene, &out->world);
    wind_init(&picture->wind, SEED, (Vec2){ 20, 20 }, 0);
    wind_set_mean(&picture->wind, mean_mps);
    wind_step(&picture->wind, (Vec2){ 20, 20 }, 0, 0);
    grid_clear(&out->world);
    if (kind == VIEW_TOPDOWN) {
        wind_draw_topdown(&picture->wind, &sim->terrain, &frame, out);
    } else {
        wind_draw_side(&picture->wind, &sim->terrain, &frame, out);
    }
    return frame;
}

static int32_t count_glyph(const Grid *g, char glyph) {
    int32_t count = 0;
    for (int32_t i = 0; i < g->cols * g->rows; i++) {
        count += g->cells[i].glyph == glyph - GLYPH_FIRST;
    }
    return count;
}

static int32_t ink_in_rows(const Grid *g, int32_t first_row, int32_t last_row) {
    int32_t count = 0;
    for (int32_t i = first_row * g->cols; i < (last_row + 1) * g->cols; i++) {
        count += g->cells[i].glyph != GLYPH_NONE;
    }
    return count;
}

static Rgb average_ink(const Grid *g) {
    int32_t r = 0, green = 0, b = 0, count = 0;
    for (int32_t i = 0; i < g->cols * g->rows; i++) {
        if (g->cells[i].glyph != GLYPH_NONE) {
            r += g->cells[i].r;
            green += g->cells[i].g;
            b += g->cells[i].b;
            count++;
        }
    }
    count = count > 0 ? count : 1;
    return (Rgb){ (uint8_t)(r / count), (uint8_t)(green / count), (uint8_t)(b / count) };
}

/* within a cell each way of the point */
static bool ink_near(const Grid *g, ScreenPos at) {
    int32_t ink = 0;
    for (int32_t i = 0; i < 9; i++) {
        CellPos cell = { floor_to_i32(at.col) + i % 3 - 1, floor_to_i32(at.row) + i / 3 - 1 };
        ink += g->cells[cell.col + cell.row * g->cols].glyph != GLYPH_NONE;
    }
    return ink > 0;
}
