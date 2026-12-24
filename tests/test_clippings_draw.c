/* A cut top of grass in the two flat views: one character where it is, and the one that lies the
 * way it does. */
#include "check.h"

#include "clippings_draw.h"
#include "sim.h"

#define COLS 160
#define ROWS 60
#define CPM 16

static const Vec3 MIDDLE = { 24, 24, 0 };

typedef struct {
    Sim sim;
    Camera camera;
    ViewOut out;
} Stage;

typedef struct {
    int32_t cells;
    CellPos at;
    char sign;
} Drawn;

static bool stage_setup(Stage *fixture);
static void stage_teardown(Stage *fixture);
static Drawn draw(Stage *stage, ViewKind view, Vec3 way, double day);

FIXTURE(Stage, stage_setup, stage_teardown)

TEST_F(Stage, sign_lies_as_the_piece_does) {
    static const struct {
        ViewKind view;
        Vec3 way;
        char sign;
    } CASES[] = {
        { VIEW_SIDE, { 0, 0, 1 }, '|' },
        { VIEW_SIDE, { 1, 0, 0 }, '-' },
        { VIEW_SIDE, { 0.71f, 0, 0.71f }, '/' },
        { VIEW_SIDE, { -0.71f, 0, 0.71f }, '\\' },
        { VIEW_TOPDOWN, { 0, 1, 0 }, '|' },
        { VIEW_TOPDOWN, { -1, 0, 0 }, '-' },
        { VIEW_TOPDOWN, { 0.71f, 0.71f, 0 }, '/' },
        { VIEW_TOPDOWN, { 0.71f, -0.71f, 0 }, '\\' },
    };
    for (size_t i = 0; i < sizeof CASES / sizeof CASES[0]; i++) {
        const Drawn drawn = draw(fixture, CASES[i].view, CASES[i].way, 0);
        CHECK_INT(drawn.cells, 1);
        CHECK_INT(drawn.sign, CASES[i].sign);
    }
}

TEST_F(Stage, dry_one_is_curled) {
    CHECK_INT(draw(fixture, VIEW_SIDE, (Vec3){ 1, 0, 0 }, 3).sign, '~');
}

/* 1 m up in the side view: 16 columns to a metre, a cell of the fine grid is half a cell */
TEST_F(Stage, it_is_drawn_where_it_is) {
    const Drawn low = draw(fixture, VIEW_SIDE, (Vec3){ 1, 0, 0 }, 0);
    fixture->sim.clippings.pieces[0].at.x += 1;
    const Drawn moved = draw(fixture, VIEW_SIDE, (Vec3){ 1, 0, 0 }, 0);
    CHECK_INT(moved.at.col - low.at.col, CPM * FINE_SCALE);
    CHECK_INT(moved.at.row, low.at.row);
}

TEST_F(Stage, both_flat_views_show_it) {
    static const ViewKind VIEWS[] = { VIEW_SIDE, VIEW_TOPDOWN };
    const ViewScene scene = {
        .sim = &fixture->sim, .camera = &fixture->camera, .alpha = 1, .focus = MIDDLE
    };
    fixture->sim.clippings.pieces[0].way = (Vec3){ 1, 0, 0 };
    for (int32_t i = 0; i < 2; i++) {
        view_draw(VIEWS[i], &scene, &fixture->out);
        const uint32_t before = view_out_hash(&fixture->out);
        fixture->sim.clippings.pieces[0].at.x += 1;
        view_draw(VIEWS[i], &scene, &fixture->out);
        CHECK(view_out_hash(&fixture->out) != before);
    }
}

static bool stage_setup(Stage *fixture) {
    if (!sim_init_with_terrain(&fixture->sim, &(SimConfig){ .seed = 1 }, 48, 48)) {
        return false;
    }
    const Clipping piece = { .at = { MIDDLE.x + 0.01f, MIDDLE.y, 0.5f }, .length_m = 0.4f };
    clippings_add(&fixture->sim.clippings, &piece);
    fixture->camera = (Camera){ MIDDLE, MIDDLE, CPM };
    return view_out_init(&fixture->out, COLS, ROWS);
}

static void stage_teardown(Stage *fixture) {
    view_out_free(&fixture->out);
    sim_shutdown(&fixture->sim);
}

static Drawn draw(Stage *stage, ViewKind view, Vec3 way, double day) {
    stage->sim.clippings.pieces[0].way = way;
    const ViewScene scene = {
        .sim = &stage->sim, .camera = &stage->camera, .alpha = 1, .focus = MIDDLE
    };
    const ViewFrame frame = view_frame_make(view, &scene, &stage->out.world);
    grid_clear(&stage->out.fine);
    if (view == VIEW_SIDE) {
        clippings_draw_side(&stage->sim.clippings, day, &frame, &stage->out);
    } else {
        clippings_draw_topdown(&stage->sim.clippings, day, &frame, &stage->out);
    }
    Drawn drawn = { 0 };
    const Grid *fine = &stage->out.fine;
    for (int32_t i = 0; i < fine->cols * fine->rows; i++) {
        if (fine->cells[i].glyph != 0) {
            drawn.cells++;
            drawn.at = (CellPos){ i % fine->cols, i / fine->cols };
            drawn.sign = (char)fine->cells[i].glyph;
        }
    }
    return drawn;
}
