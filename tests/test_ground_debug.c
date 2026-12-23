#include "check.h"

#include <math.h>

#include "ground_debug.h"
#include "sim.h"
#include "view.h"

#define POSTS_X 128 /* the grid is x 0..128 m, y 0..96 m */
#define POSTS_Y 96
#define ASLEEP_STEPS 600 /* a step is a second of calendar at the default time scale */
#define TAU_S 1200.0
#define FADE_TOLERANCE 1e-3
#define SCREEN_COLS 320 /* 40 m by 22.5 m; the grid has a spare column and row */
#define SCREEN_ROWS 90
#define CELLS_PER_METRE 8.0f
#define MIDDLE_COL ((SCREEN_COLS + 1) / 2) /* where the camera looks */
#define MIDDLE_ROW ((SCREEN_ROWS + 1) / 2)

static const Vec2 FOCUS_WEST = { 32.0f, 24.0f }; /* active rect x 0..64 m */
static const Vec2 FOCUS_EAST = { 48.0f, 24.0f }; /* active rect x 16..80 m */
static const Vec2 SLEEPER = { 8.0f, 24.0f };     /* awake only with the west focus */
static const Vec2 WAKER = { 40.0f, 24.0f };      /* awake with both */
static const Vec2 ON_HILL = { 66.0f, 62.0f };    /* 2.38 m up, and off the tile edges */
static const Vec2 ON_FLAT = { 22.0f, 22.0f };    /* far from the hill; tile edges at 20, 24 m */

typedef struct {
    Sim sim; /* for its terrain, clock and grid, which the tests step themselves */
    GroundDebug debug;
    ViewOut out;
} Stage;

static bool stage_setup(Stage *fixture);
static void stage_teardown(Stage *fixture);
static void step_at(Stage *stage, Vec2 focus, int32_t steps);
static float stain_of(const Stage *stage, Vec2 pos);
static ViewFrame frame_at(Stage *stage, ViewKind view, Vec2 centre);
static void draw_topdown(Stage *stage, Vec2 centre);
static int32_t draw_side(Stage *stage, Vec2 centre);
static int32_t glyph_at(const Stage *stage, int32_t col, int32_t row);
static int32_t glyph_of(char ch);
static int32_t count_glyph(const Stage *stage, int32_t glyph);

FIXTURE(Stage, stage_setup, stage_teardown)

TEST_F(Stage, stain_on_a_cell_corner_fills_the_12_cells_within_half_a_metre) {
    ground_debug_stain(&fixture->debug, (Vec2){ 10.0f, 10.0f });
    int32_t stained = 0;
    for (int32_t i = 0; i < fixture->sim.ground.cols * fixture->sim.ground.rows; i++) {
        stained += fixture->debug.stain[i] == 1.0f;
    }
    CHECK_INT(stained, 12);
    CHECK_NEAR(stain_of(fixture, (Vec2){ 10.1f, 9.9f }), 1, 0);
    CHECK_NEAR(stain_of(fixture, (Vec2){ 10.4f, 10.4f }), 0, 0); /* its centre is 0.53 m away */
}

TEST_F(Stage, stain_fades_to_one_over_e_in_20_game_minutes) {
    step_at(fixture, FOCUS_WEST, 1);
    ground_debug_stain(&fixture->debug, WAKER);
    for (int32_t i = 0; i < 100; i++) {
        ground_debug_step(&fixture->debug, 12.0f);
    }
    CHECK_NEAR(stain_of(fixture, WAKER), exp(-1), FADE_TOLERANCE);
}

/* so that no denormal is left to slow the loop down */
TEST_F(Stage, faint_stain_becomes_exactly_zero) {
    step_at(fixture, FOCUS_WEST, 1);
    ground_debug_stain(&fixture->debug, WAKER);
    ground_debug_step(&fixture->debug, 100.0f * 1200.0f); /* exp(-100) */
    CHECK_NEAR(stain_of(fixture, WAKER), 0, 0);
}

TEST_F(Stage, stain_that_slept_equals_one_that_was_stepped) {
    step_at(fixture, FOCUS_WEST, 1);
    ground_debug_stain(&fixture->debug, SLEEPER);
    ground_debug_stain(&fixture->debug, WAKER);
    step_at(fixture, FOCUS_EAST, ASLEEP_STEPS);
    CHECK_NEAR(stain_of(fixture, SLEEPER), 1, 0); /* a sleeping tile's field is not touched */
    step_at(fixture, FOCUS_WEST, 1);
    CHECK_REL(stain_of(fixture, SLEEPER), stain_of(fixture, WAKER), FADE_TOLERANCE);
    CHECK_NEAR(stain_of(fixture, SLEEPER), exp(-601.0 / TAU_S), FADE_TOLERANCE);
    CHECK_NEAR(fixture->debug.last_slept_s, ASLEEP_STEPS, FADE_TOLERANCE);
}

TEST_F(Stage, stain_laid_on_sleeping_ground_ages_from_when_it_was_laid) {
    step_at(fixture, FOCUS_WEST, 1);
    step_at(fixture, FOCUS_EAST, ASLEEP_STEPS);
    ground_debug_stain(&fixture->debug, SLEEPER);
    CHECK_NEAR(stain_of(fixture, SLEEPER), 1, 0);
    step_at(fixture, FOCUS_EAST, 60);
    step_at(fixture, FOCUS_WEST, 1);
    /* 0.950; aged by the sleep before it was laid as well it would be 0.577 */
    CHECK_NEAR(stain_of(fixture, SLEEPER), exp(-61.0 / TAU_S), FADE_TOLERANCE);
}

TEST_F(Stage, topdown_draws_the_tile_edges_and_the_stain) {
    step_at(fixture, ON_FLAT, 1);
    ground_debug_stain(&fixture->debug, ON_FLAT);
    draw_topdown(fixture, ON_FLAT);
    CHECK_INT(glyph_at(fixture, MIDDLE_COL, MIDDLE_ROW), glyph_of('@'));
    int32_t edge_dots = 0;
    for (int32_t row = 0; row <= SCREEN_ROWS; row++) { /* the edge at x = 24 m is 2 m east */
        edge_dots += glyph_at(fixture, MIDDLE_COL + 16, row) == glyph_of(':');
    }
    /* on every row but those of the six crossing edges; where the hill's last billionth of a metre
     * fades out, a dot moves by a row and leaves one more out */
    CHECK_NEAR(edge_dots, SCREEN_ROWS + 1 - 6, 1);
    /* the six edges at y = 12..32 m: a dash per ground cell, on every second column */
    CHECK_INT(count_glyph(fixture, glyph_of('-')), 6 * (SCREEN_COLS / 2 + 1));
    /* the inside of a clean tile, 4 m north-east of the focus, is left alone */
    CHECK_INT(glyph_at(fixture, MIDDLE_COL + 32, MIDDLE_ROW - 16), GLYPH_NONE);
}

TEST_F(Stage, topdown_draws_nothing_on_sleeping_ground) {
    step_at(fixture, ON_FLAT, 1); /* awake x -8..56 m; the screen shows x 80..120 m */
    draw_topdown(fixture, (Vec2){ 100.0f, 22.0f });
    CHECK_INT(count_glyph(fixture, GLYPH_NONE), (SCREEN_COLS + 1) * (SCREEN_ROWS + 1));
}

TEST_F(Stage, side_shows_no_stain_on_sleeping_ground) {
    step_at(fixture, FOCUS_EAST, 1);
    ground_debug_stain(&fixture->debug, SLEEPER);
    draw_side(fixture, SLEEPER);
    CHECK_INT(count_glyph(fixture, glyph_of('@')), 0);
}

/* 2.38 m at 2.8 rows per metre lift the stain into the 7th row up, and off the row it has on level
 * ground */
TEST_F(Stage, topdown_stain_is_lifted_by_the_hill) {
    step_at(fixture, ON_HILL, 1);
    ground_debug_stain(&fixture->debug, ON_HILL);
    draw_topdown(fixture, ON_HILL);
    CHECK_INT(glyph_at(fixture, MIDDLE_COL, MIDDLE_ROW - 7), glyph_of('@'));
    CHECK_INT(glyph_at(fixture, MIDDLE_COL, MIDDLE_ROW), GLYPH_NONE);
}

TEST_F(Stage, side_draws_ticks_under_the_surface_and_the_stain_on_it) {
    step_at(fixture, ON_FLAT, 1);
    ground_debug_stain(&fixture->debug, ON_FLAT);
    const int32_t sea_row = draw_side(fixture, ON_FLAT);
    CHECK_INT(glyph_at(fixture, MIDDLE_COL, sea_row), glyph_of('@'));
    /* the tile edge at x = 24 m, one row under the surface */
    CHECK_INT(glyph_at(fixture, MIDDLE_COL + 16, sea_row + 1), glyph_of('|'));
    CHECK_INT(count_glyph(fixture, glyph_of('|')), 10 * 2); /* 40 m of ground, 2 rows deep */
}

/* 2.38 m at 4 rows per metre put the surface 9.5 rows above sea level: into the 10th row up */
TEST_F(Stage, side_stain_lies_on_the_surface_of_the_hill) {
    step_at(fixture, ON_HILL, 1);
    ground_debug_stain(&fixture->debug, ON_HILL);
    const int32_t sea_row = draw_side(fixture, ON_HILL);
    CHECK_INT(glyph_at(fixture, MIDDLE_COL, sea_row - 10), glyph_of('@'));
}

/* or a mark would hide the feet that stand on it */
TEST_F(Stage, stain_recolours_the_ground_and_leaves_its_depth) {
    Grid *world = &fixture->out.world;
    const int32_t middle = MIDDLE_COL + MIDDLE_ROW * world->cols;
    step_at(fixture, ON_FLAT, 1);
    ground_debug_stain(&fixture->debug, ON_FLAT);
    const ViewFrame frame = frame_at(fixture, VIEW_TOPDOWN, ON_FLAT);
    const float ground_depth_m = ON_FLAT.y + 0.1f;
    world->depth_m[middle] = ground_depth_m;
    ground_debug_draw_topdown(&fixture->debug, &fixture->sim.terrain, &frame, world);
    CHECK_INT(glyph_at(fixture, MIDDLE_COL, MIDDLE_ROW), glyph_of('@'));
    CHECK_NEAR(world->depth_m[middle], ground_depth_m, 0);
}

TEST_F(Stage, stain_behind_something_nearer_is_not_drawn) {
    Grid *world = &fixture->out.world;
    step_at(fixture, ON_FLAT, 1);
    ground_debug_stain(&fixture->debug, ON_FLAT);
    const ViewFrame frame = frame_at(fixture, VIEW_TOPDOWN, ON_FLAT);
    const Cell wall = cell_of('W', (Rgb){ 0 });
    grid_put_depth(world, (CellPos){ MIDDLE_COL, MIDDLE_ROW }, ON_FLAT.y - 1.0f, wall);
    ground_debug_draw_topdown(&fixture->debug, &fixture->sim.terrain, &frame, world);
    CHECK_INT(glyph_at(fixture, MIDDLE_COL, MIDDLE_ROW), glyph_of('W'));
}

TEST_F(Stage, init_without_a_free_layer_fails_and_shutdown_is_safe_twice) {
    GroundDebug extra = { 0 };
    int32_t registered = 1; /* the fixture's own */
    const GroundLayer layer = fixture->sim.ground.layers[0];
    while (registered < GROUND_MAX_LAYERS && ground_layer_register(&fixture->sim.ground, layer)) {
        registered++;
    }
    CHECK_INT(registered, GROUND_MAX_LAYERS);
    CHECK(!ground_debug_init(&extra, &fixture->sim.ground));
    CHECK(extra.stain == NULL);
    ground_debug_shutdown(&extra);
}

static bool stage_setup(Stage *fixture) {
    if (!sim_init_with_terrain(&fixture->sim, &(SimConfig){ .seed = 1 }, POSTS_X, POSTS_Y)) {
        return false;
    }
    terrain_add_hill(&fixture->sim.terrain, (Vec2){ 64.0f, 64.0f }, 2.5f, 9.0f);
    return ground_debug_init(&fixture->debug, &fixture->sim.ground) &&
           view_out_init(&fixture->out, SCREEN_COLS, SCREEN_ROWS);
}

static void stage_teardown(Stage *fixture) {
    view_out_free(&fixture->out);
    ground_debug_shutdown(&fixture->debug);
    sim_shutdown(&fixture->sim);
}

static void step_at(Stage *stage, Vec2 focus, int32_t steps) {
    SimClock *clock = &stage->sim.clock;
    for (int32_t i = 0; i < steps; i++) {
        clock_step(clock);
        ground_step(&stage->sim.ground, focus, clock);
        ground_debug_step(&stage->debug, clock_calendar_dt_s(clock));
    }
}

static float stain_of(const Stage *stage, Vec2 pos) {
    return stage->debug.stain[ground_index_at(&stage->sim.ground, pos)];
}

/* the frame of a camera that looks at centre at sea level, over a cleared grid */
static ViewFrame frame_at(Stage *stage, ViewKind view, Vec2 centre) {
    const Vec3 look_at = { centre.x, centre.y, 0 };
    const Camera camera = { look_at, look_at, CELLS_PER_METRE };
    const ViewScene scene = { &stage->sim, &camera, 1.0f, look_at, &stage->debug, 0 };
    grid_clear(&stage->out.world);
    return view_frame_make(view, &scene, &stage->out.world);
}

static void draw_topdown(Stage *stage, Vec2 centre) {
    const ViewFrame frame = frame_at(stage, VIEW_TOPDOWN, centre);
    ground_debug_draw_topdown(&stage->debug, &stage->sim.terrain, &frame, &stage->out.world);
}

/* returns the grid row whose top is at sea level */
static int32_t draw_side(Stage *stage, Vec2 centre) {
    const ViewFrame frame = frame_at(stage, VIEW_SIDE, centre);
    ground_debug_draw_side(&stage->debug, &stage->sim.terrain, &frame, &stage->out.world);
    return -frame.origin_row;
}

static int32_t glyph_at(const Stage *stage, int32_t col, int32_t row) {
    return stage->out.world.cells[col + row * stage->out.world.cols].glyph;
}

static int32_t glyph_of(char ch) {
    return cell_of(ch, (Rgb){ 0 }).glyph;
}

static int32_t count_glyph(const Stage *stage, int32_t glyph) {
    int32_t count = 0;
    for (int32_t i = 0; i < stage->out.world.cols * stage->out.world.rows; i++) {
        count += stage->out.world.cells[i].glyph == glyph;
    }
    return count;
}
