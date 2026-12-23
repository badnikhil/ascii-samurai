#include "selftest.h"

#include <math.h>

#include "check.h"
#include "ground_debug.h"
#include "world.h"

#define STEP_DT_S (1.0f / 60.0f)
#define ASLEEP_STEPS 600
#define FADE_TOLERANCE 1e-3f
#define SCREEN_COLS 320
#define SCREEN_ROWS 90
#define SCREEN_CPM 8.0f
#define SCREEN_RPM 4.0f
#define SCREEN_RISE_RPM 2.8f
#define SIDE_HORIZON_ROW 64

static const GroundRect EXTENT = { 0, 0, 512, 384 }; /* x 0..128 m, y 0..96 m */
static const Vec2 FOCUS_WEST = { 32.0f, 24.0f };     /* active rect x 0..64 m */
static const Vec2 FOCUS_EAST = { 48.0f, 24.0f };     /* active rect x 16..80 m */
static const Vec2 SLEEPER = { 8.0f, 24.0f };         /* awake only with the west focus */
static const Vec2 WAKER = { 40.0f, 24.0f };          /* awake with both */
static const Vec2 ON_HILL = { 66.0f, 62.0f };        /* 2.38 m up, and off the tile edges */
static const Vec2 FLAT_FOCUS = { 22.0f, 22.0f };     /* far from the hill; tile edges at 20, 24 m */

typedef struct {
    GroundGrid grid;
    GroundDebug debug;
    bool ready;
} Fixture;

static int32_t test_stain_fills_a_disc(void);
static int32_t test_stain_fades_to_one_over_e_in_tau(void);
static int32_t test_faint_stain_becomes_exactly_zero(void);
static int32_t test_slept_stain_equals_stepped_stain(void);
static int32_t test_stain_on_sleeping_ground_ages_from_its_own_time(void);
static int32_t test_topdown_draws_lattice_and_stain(void);
static int32_t test_topdown_draws_nothing_beyond_the_active_rect(void);
static int32_t test_side_draws_ticks_and_stain(void);
static int32_t test_layer_lies_on_the_hill(void);
static void fixture_init(Fixture *fixture);
static void fixture_free(Fixture *fixture);
static void step_at(Fixture *fixture, Vec2 focus, int32_t steps);
static float stain_of(const Fixture *fixture, Vec2 pos);
static GroundTopdownFrame topdown_frame_at(Vec2 centre);
static CellPos topdown_cell_of(GroundTopdownFrame frame, Vec2 pos);
static int32_t count_glyph(const Grid *g, char ch);

int32_t test_ground_debug_run(void) {
    return test_stain_fills_a_disc() + test_stain_fades_to_one_over_e_in_tau() +
           test_faint_stain_becomes_exactly_zero() + test_slept_stain_equals_stepped_stain() +
           test_stain_on_sleeping_ground_ages_from_its_own_time() +
           test_topdown_draws_lattice_and_stain() +
           test_topdown_draws_nothing_beyond_the_active_rect() + test_side_draws_ticks_and_stain() +
           test_layer_lies_on_the_hill();
}

static int32_t test_stain_fills_a_disc(void) {
    int32_t failures = 0;
    Fixture f;
    fixture_init(&f);
    CHECK(f.ready, "fixture");
    if (f.ready) {
        ground_debug_stain(&f.debug, (Vec2){ 10.0f, 10.0f }); /* on a cell corner */
        int32_t stained = 0;
        for (int32_t i = 0; i < f.grid.cols * f.grid.rows; i++) {
            stained += f.debug.stain[i] == 1.0f;
        }
        CHECK(stained == 12, "a 0.5 m disc on a cell corner holds 12 cell centres");
        CHECK(stain_of(&f, (Vec2){ 10.1f, 9.9f }) == 1.0f, "the cell beside the centre is stained");
        CHECK(stain_of(&f, (Vec2){ 10.4f, 10.4f }) == 0.0f, "the diagonal cell 0.53 m away is not");
    }
    fixture_free(&f);
    return failures;
}

static int32_t test_stain_fades_to_one_over_e_in_tau(void) {
    int32_t failures = 0;
    Fixture f;
    fixture_init(&f);
    CHECK(f.ready, "fixture");
    if (f.ready) {
        step_at(&f, FOCUS_WEST, 1);
        ground_debug_stain(&f.debug, WAKER);
        int32_t steps = (int32_t)(GROUND_STAIN_TAU_S / STEP_DT_S);
        for (int32_t i = 0; i < steps; i++) {
            ground_debug_step(&f.debug, STEP_DT_S);
        }
        CHECK(fabsf(stain_of(&f, WAKER) - expf(-1.0f)) < FADE_TOLERANCE,
              "after tau of small steps the stain is 1/e");
    }
    fixture_free(&f);
    return failures;
}

static int32_t test_faint_stain_becomes_exactly_zero(void) {
    int32_t failures = 0;
    Fixture f;
    fixture_init(&f);
    CHECK(f.ready, "fixture");
    if (f.ready) {
        step_at(&f, FOCUS_WEST, 1);
        ground_debug_stain(&f.debug, WAKER);
        ground_debug_step(&f.debug, 100.0f * GROUND_STAIN_TAU_S); /* exp(-100) is a denormal */
        CHECK(stain_of(&f, WAKER) == 0.0f, "a stain below the floor is 0, never a denormal");
    }
    fixture_free(&f);
    return failures;
}

static int32_t test_slept_stain_equals_stepped_stain(void) {
    int32_t failures = 0;
    Fixture f;
    fixture_init(&f);
    CHECK(f.ready, "fixture");
    if (f.ready) {
        step_at(&f, FOCUS_WEST, 1);
        ground_debug_stain(&f.debug, SLEEPER);
        ground_debug_stain(&f.debug, WAKER);
        step_at(&f, FOCUS_EAST, ASLEEP_STEPS);
        CHECK(stain_of(&f, SLEEPER) == 1.0f, "a sleeping tile's field is not touched");
        step_at(&f, FOCUS_WEST, 1);
        float slept = stain_of(&f, SLEEPER), stepped = stain_of(&f, WAKER);
        float expected = expf(-(float)(ASLEEP_STEPS + 1) * STEP_DT_S / GROUND_STAIN_TAU_S);
        CHECK(fabsf(slept - stepped) < FADE_TOLERANCE * stepped,
              "one catch-up over 600 steps equals 600 steps of fading");
        CHECK(fabsf(slept - expected) < FADE_TOLERANCE, "and both equal exp(-t / tau)");
        CHECK(fabsf(f.debug.last_slept_s - ASLEEP_STEPS * STEP_DT_S) < FADE_TOLERANCE,
              "the layer was told it slept 600 steps");
    }
    fixture_free(&f);
    return failures;
}

static int32_t test_stain_on_sleeping_ground_ages_from_its_own_time(void) {
    int32_t failures = 0;
    Fixture f;
    fixture_init(&f);
    CHECK(f.ready, "fixture");
    if (f.ready) {
        step_at(&f, FOCUS_WEST, 1);
        step_at(&f, FOCUS_EAST, ASLEEP_STEPS);
        ground_debug_stain(&f.debug, SLEEPER);
        CHECK(stain_of(&f, SLEEPER) == 1.0f, "the stain is laid while the tile sleeps");
        step_at(&f, FOCUS_EAST, 60);
        step_at(&f, FOCUS_WEST, 1);
        float expected = expf(-61.0f * STEP_DT_S / GROUND_STAIN_TAU_S); /* 0.950; not 0.577 */
        CHECK(fabsf(stain_of(&f, SLEEPER) - expected) < FADE_TOLERANCE,
              "it has faded by the second since it was laid, not by the sleep before that");
    }
    fixture_free(&f);
    return failures;
}

static int32_t test_topdown_draws_lattice_and_stain(void) {
    int32_t failures = 0;
    Fixture f;
    fixture_init(&f);
    World world;
    Grid out;
    world_init(&world, 1);
    if (!f.ready || !grid_init(&out, SCREEN_COLS, SCREEN_ROWS)) {
        CHECK(false, "fixture");
        fixture_free(&f);
        return failures;
    }
    step_at(&f, FLAT_FOCUS, 1);
    ground_debug_stain(&f.debug, FLAT_FOCUS);
    GroundTopdownFrame frame = topdown_frame_at(FLAT_FOCUS);
    ground_debug_draw_topdown(&f.debug, &world.terrain, frame, &out);
    CellPos centre = topdown_cell_of(frame, FLAT_FOCUS);
    CellPos on_edge = topdown_cell_of(frame, (Vec2){ 24.01f, 22.0f });
    CellPos in_tile = topdown_cell_of(frame, (Vec2){ 26.0f, 26.0f });
    CHECK(out.cells[centre.col + centre.row * out.cols].glyph == cell_of('@', (Rgb){ 0 }).glyph,
          "a fresh stain is the densest ramp glyph under the focus");
    int32_t edge_dots = 0;
    for (int32_t row = 0; row < out.rows; row++) {
        edge_dots +=
            out.cells[on_edge.col + row * out.cols].glyph == cell_of(':', (Rgb){ 0 }).glyph;
    }
    CHECK(edge_dots >= SCREEN_ROWS / 2 - 6 && edge_dots <= SCREEN_ROWS / 2,
          "the tile edge at x = 24 m is a column of ':' on every second row");
    CHECK(count_glyph(&out, '-') == 6 * SCREEN_COLS / 2,
          "the six tile edges at y = 12..32 m are a '-' on every second column");
    CHECK(out.cells[in_tile.col + in_tile.row * out.cols].glyph == GLYPH_NONE,
          "the inside of a clean tile is left alone");
    grid_free(&out);
    fixture_free(&f);
    return failures;
}

static int32_t test_topdown_draws_nothing_beyond_the_active_rect(void) {
    int32_t failures = 0;
    Fixture f;
    fixture_init(&f);
    World world;
    Grid out;
    world_init(&world, 1);
    if (!f.ready || !grid_init(&out, SCREEN_COLS, SCREEN_ROWS)) {
        CHECK(false, "fixture");
        fixture_free(&f);
        return failures;
    }
    step_at(&f, FLAT_FOCUS, 1); /* active x -8..56 m: the screen below shows x 80..120 m */
    ground_debug_draw_topdown(&f.debug, &world.terrain, topdown_frame_at((Vec2){ 100.0f, 22.0f }),
                              &out);
    int32_t inked = 0;
    for (int32_t i = 0; i < out.cols * out.rows; i++) {
        inked += out.cells[i].glyph != GLYPH_NONE;
    }
    CHECK(inked == 0, "sleeping ground has no lattice");
    grid_free(&out);
    fixture_free(&f);
    return failures;
}

static int32_t test_side_draws_ticks_and_stain(void) {
    int32_t failures = 0;
    Fixture f;
    fixture_init(&f);
    World world;
    Grid out;
    world_init(&world, 1);
    if (!f.ready || !grid_init(&out, SCREEN_COLS, SCREEN_ROWS)) {
        CHECK(false, "fixture");
        fixture_free(&f);
        return failures;
    }
    step_at(&f, FLAT_FOCUS, 1);
    ground_debug_stain(&f.debug, FLAT_FOCUS);
    float origin_col = FLAT_FOCUS.x * SCREEN_CPM - SCREEN_COLS / 2;
    GroundSideFrame frame = { SCREEN_CPM, SCREEN_RPM, origin_col, FLAT_FOCUS.y, SIDE_HORIZON_ROW };
    ground_debug_draw_side(&f.debug, &world.terrain, frame, &out);
    int32_t edge_col = (int32_t)(24.0f * SCREEN_CPM - origin_col); /* the tile edge at x = 24 m */
    CHECK(out.cells[SCREEN_COLS / 2 + SIDE_HORIZON_ROW * out.cols].glyph ==
              cell_of('@', (Rgb){ 0 }).glyph,
          "the stain is on the surface row under the focus");
    CHECK(out.cells[edge_col + (SIDE_HORIZON_ROW + 1) * out.cols].glyph ==
              cell_of('|', (Rgb){ 0 }).glyph,
          "a tile edge is a tick just under the surface");
    CHECK(count_glyph(&out, '|') == 10 * 2, "40 m of cross-section show 10 ticks, 2 rows deep");
    grid_free(&out);
    fixture_free(&f);
    return failures;
}

static int32_t test_layer_lies_on_the_hill(void) {
    int32_t failures = 0;
    Fixture f;
    fixture_init(&f);
    World world;
    Grid top, side;
    world_init(&world, 1);
    const bool has_top = grid_init(&top, SCREEN_COLS, SCREEN_ROWS);
    const bool has_side = grid_init(&side, SCREEN_COLS, SCREEN_ROWS);
    CHECK(f.ready && has_top && has_side, "fixture");
    if (f.ready && has_top && has_side) {
        step_at(&f, ON_HILL, 1);
        ground_debug_stain(&f.debug, ON_HILL);
        const GroundTopdownFrame frame = topdown_frame_at(ON_HILL);
        ground_debug_draw_topdown(&f.debug, &world.terrain, frame, &top);
        const CellPos flat = topdown_cell_of(frame, ON_HILL);
        const uint8_t stain = cell_of('@', (Rgb){ 0 }).glyph;
        CHECK(top.cells[flat.col + (flat.row - 7) * top.cols].glyph == stain &&
                  top.cells[flat.col + flat.row * top.cols].glyph != stain,
              "top-down: 2.38 m at 2.8 rows per metre lift the stain into the 7th row up");
        const GroundSideFrame cut = { SCREEN_CPM, SCREEN_RPM,
                                      ON_HILL.x * SCREEN_CPM - SCREEN_COLS / 2, ON_HILL.y,
                                      SIDE_HORIZON_ROW };
        ground_debug_draw_side(&f.debug, &world.terrain, cut, &side);
        CHECK(side.cells[SCREEN_COLS / 2 + (SIDE_HORIZON_ROW - 9) * side.cols].glyph == stain,
              "side: 9.5 rows of hill put the surface 9 rows above the horizon row");
    }
    grid_free(&top);
    grid_free(&side);
    fixture_free(&f);
    return failures;
}

/* in place: the layer keeps pointers to the grid and to the debug state */
static void fixture_init(Fixture *fixture) {
    *fixture = (Fixture){ 0 };
    if (ground_init(&fixture->grid, EXTENT)) {
        fixture->ready = ground_debug_init(&fixture->debug, &fixture->grid);
    }
}

static void fixture_free(Fixture *fixture) {
    ground_debug_shutdown(&fixture->debug);
    ground_shutdown(&fixture->grid);
}

static void step_at(Fixture *fixture, Vec2 focus, int32_t steps) {
    for (int32_t i = 0; i < steps; i++) {
        ground_step(&fixture->grid, focus, STEP_DT_S);
        ground_debug_step(&fixture->debug, STEP_DT_S);
    }
}

static float stain_of(const Fixture *fixture, Vec2 pos) {
    return fixture->debug.stain[ground_index_at(&fixture->grid, pos)];
}

static GroundTopdownFrame topdown_frame_at(Vec2 centre) {
    return (GroundTopdownFrame){ SCREEN_CPM, SCREEN_RPM, SCREEN_RISE_RPM,
                                 centre.x * SCREEN_CPM - SCREEN_COLS / 2,
                                 -centre.y * SCREEN_RPM - SCREEN_ROWS / 2 };
}

/* on flat ground (no lift) */
static CellPos topdown_cell_of(GroundTopdownFrame frame, Vec2 pos) {
    return (CellPos){ ground_floor(pos.x * frame.cpm - frame.origin_col),
                      ground_floor(-pos.y * frame.rpm - frame.origin_row) };
}

static int32_t count_glyph(const Grid *g, char ch) {
    int32_t count = 0;
    const uint8_t glyph = cell_of(ch, (Rgb){ 0 }).glyph;
    for (int32_t i = 0; i < g->cols * g->rows; i++) {
        count += g->cells[i].glyph == glyph;
    }
    return count;
}
