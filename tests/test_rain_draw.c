/* rain in the flat views: streaks that lean as the drops fly, splashes where they land, and
 * nothing at all in dry weather */
#include "check.h"

#include "clock.h"
#include "rain_draw.h"
#include "sim.h"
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

FIXTURE(Shower, shower_setup, shower_teardown)

TEST_F(Shower, dry_weather_draws_nothing) {
    fixture->sim.rain.landed = 1; /* the last one of a shower that is over */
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
