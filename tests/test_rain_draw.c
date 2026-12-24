/* rain in the flat views: streaks that lean as the drops fly, splashes where they land, and
 * nothing at all in dry weather */
#include "check.h"

#include "clock.h"
#include "rain_draw.h"
#include "scene.h"
#include "view.h"

#define COLS 160
#define ROWS 90
#define CPM 16.0f
static const Vec2 LOOKED_AT_M = { 64, 64 };

typedef struct {
    Sim sim;
    ViewOut out;
    Camera camera;
} Shower;

static bool shower_setup(Shower *fixture);
static void shower_teardown(Shower *fixture);
static ViewFrame frame_of(Shower *shower, ViewKind kind);
static int32_t cells_with(const Grid *grid, char glyph);
static int32_t drawn_cells(const Grid *grid);
static void add_drop(Rain *rain, Vec3 at, Vec3 speed);
static void rain_everywhere(Shower *shower);
static int32_t cells_in(const Grid *grid, CellRect rect);
static int32_t brightest_of(const Grid *grid);

FIXTURE(Shower, shower_setup, shower_teardown)

TEST_F(Shower, dry_weather_draws_nothing) {
    fixture->sim.rain.step = 200; /* long after the last one */
    fixture->sim.rain.landed = 1;
    fixture->sim.rain.landings[0] = (RainLanding){ .at = { LOOKED_AT_M.x, LOOKED_AT_M.y, 0 },
                                                   .diameter_mm = 3,
                                                   .has_crown = 1 };
    for (ViewKind kind = VIEW_TOPDOWN; kind <= VIEW_SIDE; kind++) {
        const ViewFrame frame = frame_of(fixture, kind);
        (kind == VIEW_SIDE ? rain_draw_side : rain_draw_topdown)(&fixture->sim.rain, &frame,
                                                                 &fixture->out);
        CHECK_INT(drawn_cells(&fixture->out.fine), 0);
    }
}

TEST_F(Shower, side_view_shows_the_slant_of_a_drop) {
    const ViewFrame frame = frame_of(fixture, VIEW_SIDE);
    const Vec3 at = { LOOKED_AT_M.x, LOOKED_AT_M.y, 1 };
    add_drop(&fixture->sim.rain, at, (Vec3){ 0, 0, -8 });
    rain_draw_side(&fixture->sim.rain, &frame, &fixture->out);
    CHECK(cells_with(&fixture->out.fine, '|') > 1);
    grid_clear(&fixture->out.fine);
    fixture->sim.rain.count = 0;
    add_drop(&fixture->sim.rain, at, (Vec3){ 8, 0, -8 }); /* to the right and down */
    rain_draw_side(&fixture->sim.rain, &frame, &fixture->out);
    CHECK(cells_with(&fixture->out.fine, '\\') > 1);
    CHECK_INT(cells_with(&fixture->out.fine, '|'), 0);
}

TEST_F(Shower, large_drop_leaves_a_crown_a_small_one_a_spot_and_water_a_ring) {
    Rain *rain = &fixture->sim.rain;
    const ViewFrame frame = frame_of(fixture, VIEW_TOPDOWN);
    add_drop(rain, (Vec3){ 0, 0, 5 }, (Vec3){ 0, 0, -8 }); /* out of the picture: it rains */
    rain->step = 100;
    rain->landed = 1;
    rain->landings[0] = (RainLanding){
        .at = { LOOKED_AT_M.x, LOOKED_AT_M.y, 0 }, .diameter_mm = 3, .step = 99, .has_crown = 1
    };
    rain_draw_topdown(rain, &frame, &fixture->out);
    CHECK_INT(cells_with(&fixture->out.fine, 'o'), 1);
    CHECK_INT(drawn_cells(&fixture->out.fine), 3);
    grid_clear(&fixture->out.fine);
    rain->landings[0].has_crown = 0;
    rain_draw_topdown(rain, &frame, &fixture->out);
    CHECK_INT(cells_with(&fixture->out.fine, '.'), 1);
    grid_clear(&fixture->out.fine);
    rain->landings[0].surface = RAIN_ON_WATER;
    rain->step = 130; /* a crown would be over */
    rain_draw_topdown(rain, &frame, &fixture->out);
    CHECK_INT(cells_with(&fixture->out.fine, '('), 1);
    CHECK_INT(cells_with(&fixture->out.fine, ')'), 1);
    grid_clear(&fixture->out.fine);
    rain->step = 150;
    rain_draw_topdown(rain, &frame, &fixture->out);
    CHECK_INT(drawn_cells(&fixture->out.fine), 0);
}

/* the picture is 40 m wide, the box of drops 20 m, and it ends 9 m over the ground */
TEST_F(Shower, rain_fills_a_picture_that_is_wider_and_higher_than_its_box) {
    fixture->camera.cells_per_metre = 4;
    rain_everywhere(fixture);
    for (ViewKind kind = VIEW_TOPDOWN; kind <= VIEW_SIDE; kind++) {
        const ViewFrame frame = frame_of(fixture, kind);
        const Grid *fine = &fixture->out.fine;
        grid_clear(&fixture->out.fine);
        (kind == VIEW_SIDE ? rain_draw_side : rain_draw_topdown)(&fixture->sim.rain, &frame,
                                                                 &fixture->out);
        const int32_t rows = kind == VIEW_SIDE ? fine->rows / 2 : fine->rows, tenth = COLS / 5;
        const int32_t middle =
            cells_in(fine, (CellRect){ COLS - tenth / 2, 0, COLS + tenth / 2 - 1, rows - 1 });
        CHECK(middle > 20);
        CHECK_REL(cells_in(fine, (CellRect){ 0, 0, tenth - 1, rows - 1 }), middle, 0.6);
        CHECK_REL(cells_in(fine, (CellRect){ 2 * COLS - tenth, 0, 2 * COLS - 1, rows - 1 }), middle,
                  0.6);
        const int32_t top = cells_in(fine, (CellRect){ 0, 0, 2 * COLS - 1, rows / 4 - 1 });
        const int32_t below = cells_in(fine, (CellRect){ 0, rows / 4, 2 * COLS - 1, rows / 2 - 1 });
        CHECK_REL(top, below, 0.4);
    }
}

TEST_F(Shower, drop_comes_into_the_picture_little_by_little) {
    const ViewFrame frame = frame_of(fixture, VIEW_TOPDOWN);
    Rain *rain = &fixture->sim.rain;
    int32_t before = -1;
    for (float under_lid_m = 0; under_lid_m < 2; under_lid_m += 0.5f) {
        rain->count = 0;
        add_drop(rain, (Vec3){ LOOKED_AT_M.x, LOOKED_AT_M.y, RAIN_HIGH_M - under_lid_m },
                 (Vec3){ 0, 0, -8 });
        /* seen from above it is farther up the picture */
        rain->y_m[0] -= (RAIN_HIGH_M - under_lid_m) * 0.7f;
        grid_clear(&fixture->out.fine);
        rain_draw_topdown(rain, &frame, &fixture->out);
        const int32_t brightest = brightest_of(&fixture->out.fine);
        CHECK(under_lid_m > 0 ? brightest > before || brightest > 200 : brightest == 0);
        before = brightest;
    }
    CHECK(before > 200);
}

TEST_F(Shower, both_flat_pictures_have_the_rain_in_them) {
    static Scene scene;
    REQUIRE(scene_init(&scene, &(SceneConfig){ .def = scene_find("meadow"),
                                               .sim = { .seed = 7 },
                                               .cells_per_metre = CPM }));
    scene_hold_rain(&scene, 20);
    const Input still = input_neutral();
    scene_step(&scene, &still);
    const int32_t drops = scene.sim.rain.count;
    for (ViewKind kind = VIEW_TOPDOWN; kind <= VIEW_SIDE; kind++) {
        scene_set_display(&scene, kind, CPM);
        scene_draw(&scene, 1, &fixture->out);
        const uint32_t wet = view_out_hash(&fixture->out);
        scene.sim.rain.count = 0;
        scene.sim.rain.landed = 0;
        scene_draw(&scene, 1, &fixture->out);
        CHECK(view_out_hash(&fixture->out) != wet);
        scene.sim.rain.count = drops;
    }
    scene_shutdown(&scene);
}

static bool shower_setup(Shower *fixture) {
    const Vec3 look_at = { LOOKED_AT_M.x, LOOKED_AT_M.y, 0 };
    fixture->camera = (Camera){ look_at, look_at, CPM };
    if (!sim_init(&fixture->sim, &(SimConfig){ .seed = 7 }) ||
        !view_out_init(&fixture->out, COLS, ROWS)) {
        return false;
    }
    grid_clear(&fixture->out.fine);
    return true;
}

static void shower_teardown(Shower *fixture) {
    view_out_free(&fixture->out);
    sim_shutdown(&fixture->sim);
}

static ViewFrame frame_of(Shower *shower, ViewKind kind) {
    const ViewScene scene = {
        .sim = &shower->sim, .camera = &shower->camera, .alpha = 1, .focus = shower->camera.look_at
    };
    return view_frame_make(kind, &scene, &shower->out.world);
}

static int32_t cells_with(const Grid *grid, char glyph) {
    int32_t count = 0;
    for (int32_t i = 0; i < grid->cols * grid->rows; i++) {
        count += grid->cells[i].glyph == cell_of(glyph, (Rgb){ 0, 0, 0 }).glyph;
    }
    return count;
}

static int32_t drawn_cells(const Grid *grid) {
    int32_t count = 0;
    for (int32_t i = 0; i < grid->cols * grid->rows; i++) {
        count += grid->cells[i].glyph != GLYPH_NONE;
    }
    return count;
}

static void add_drop(Rain *rain, Vec3 at, Vec3 speed) {
    const int32_t i = rain->count++;
    rain->x_m[i] = at.x;
    rain->y_m[i] = at.y;
    rain->z_m[i] = at.z;
    rain->east_mps[i] = speed.x;
    rain->north_mps[i] = speed.y;
    rain->fall_mps[i] = -speed.z;
    rain->diameter_mm[i] = 3;
}

static void rain_everywhere(Shower *shower) {
    const RainAround around = { .air = &shower->sim.atmosphere,
                                .wind = &shower->sim.wind,
                                .terrain = &shower->sim.terrain,
                                .colliders = &shower->sim.colliders,
                                .centre_m = LOOKED_AT_M };
    sim_hold_rain(&shower->sim, 20);
    rain_step(&shower->sim.rain, &around, SIM_DT_S);
    shower->sim.rain.landed = 0;
}

static int32_t cells_in(const Grid *grid, CellRect rect) {
    int32_t count = 0;
    for (int32_t row = rect.top; row <= rect.bottom; row++) {
        for (int32_t col = rect.left; col <= rect.right; col++) {
            count += grid->cells[row * grid->cols + col].glyph != GLYPH_NONE;
        }
    }
    return count;
}

static int32_t brightest_of(const Grid *grid) {
    int32_t most = 0;
    for (int32_t i = 0; i < grid->cols * grid->rows; i++) {
        const Cell *cell = &grid->cells[i];
        most = cell->glyph != GLYPH_NONE && cell->b > most ? cell->b : most;
    }
    return most;
}
