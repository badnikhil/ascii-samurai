/* What stands in the sea stands in the water of the side view, not before it: each test draws the
 * same picture with the sea and without it, and compares the figures. */
#include "check.h"

#include <math.h>
#include <string.h>

#include "sim.h"
#include "view.h"
#include "view_grounds.h"
#include "water_draw.h"

#define SCREEN_COLS 160
#define SCREEN_ROWS 90
#define CPM 16.0f
#define SHORE_M 60.0f
#define BEACH_X_M 59.7f /* dry, and still in the picture */
#define BED_SLOPE 0.25f /* the bed falls to the east */
#define CUT_Y_M 40.0f
#define DEEP_X_M 64.4f /* where she stands; the sea is 1.1 m deep there */

typedef struct {
    Sim sim;
    ViewOut with_sea, dry;
    Camera camera;
    ViewScene scene;
    ViewFrame frame;
} Shore;

typedef struct { /* one grid of figures in both pictures */
    const Grid *wet, *dry;
    const ViewFrame *frame;
    int32_t scale;
} Pair;

typedef struct {
    int32_t above, line, below; /* cells with a figure in them in the dry picture */
    int32_t wrong_above, wrong_line, wrong_below;
} Tally;

static bool shore_setup(Shore *fixture);
static void shore_teardown(Shore *fixture);
static void add_post(Shore *shore, Vec2 at, float height_m);
static void draw_both(Shore *shore);
static Tally compare(const Pair *pair);
static bool is_figure(const Pair *pair, int32_t i);
static float height_of_row(const Pair *pair, int32_t row);
static bool is_mixed(Cell wet, Cell dry);
static double kept_at(const Pair *pair, float deep_m);

FIXTURE(Shore, shore_setup, shore_teardown)

/* on her own grid: dry above the surface, its line across her, and mixed with the water below */
TEST_F(Shore, hero_is_behind_the_surface_and_in_the_water_below_it) {
    const int32_t hero = world_add_entity(&fixture->sim.world, (Vec3){ 0 }, 0.3f, 1.65f);
    sim_set_hero(&fixture->sim, hero);
    sim_place_hero(&fixture->sim, (Vec2){ DEEP_X_M, CUT_Y_M });
    draw_both(fixture);
    const ViewFrame hers = view_hero_frame(&fixture->frame);
    const Pair pair = { &fixture->with_sea.hero, &fixture->dry.hero, &hers, HERO_SCALE };
    const Tally cells = compare(&pair);
    CHECK(cells.above > 80 && cells.line > 5 && cells.below > 300);
    CHECK_INT(cells.wrong_above, 0);
    CHECK_INT(cells.wrong_line, 0);
    CHECK_INT(cells.wrong_below, 0);
}

TEST_F(Shore, post_in_the_sea_is_in_the_water_and_one_on_the_beach_is_not) {
    add_post(fixture, (Vec2){ DEEP_X_M + 1, CUT_Y_M }, 2);
    add_post(fixture, (Vec2){ BEACH_X_M, CUT_Y_M }, 1);
    draw_both(fixture);
    const Pair pair = { &fixture->with_sea.fine, &fixture->dry.fine, &fixture->frame, FINE_SCALE };
    const Tally cells = compare(&pair);
    CHECK(cells.above > 100 && cells.line > 5 && cells.below > 100);
    CHECK_INT(cells.wrong_above + cells.wrong_line + cells.wrong_below, 0);
}

/* what reaches down into the beach below the height of the sea is not under water there */
TEST_F(Shore, ground_beside_the_sea_is_dry) {
    draw_both(fixture);
    fixture->sim.terrain.sea_level_m = 0;
    const ViewFrame *f = &fixture->frame;
    Grid *fine = &fixture->with_sea.fine;
    grid_clear(fine);
    draw_figure_box(fine, f, (FigureBox){ { BEACH_X_M, CUT_Y_M, -1 }, 0.3f, 2, 1, 0, FIGURE_WOOD });
    const uint32_t before = grid_hash(fine);
    CHECK(
        fine->depth_m[(int32_t)((BEACH_X_M - f->origin.x) * CPM * FINE_SCALE) +
                      (int32_t)((f->origin.z + 0.5f) * f->row_per_z_m * FINE_SCALE) * fine->cols] <
        DEPTH_FAR_M);
    water_draw_side(&fixture->sim.terrain, f, &fixture->with_sea);
    CHECK_INT(grid_hash(fine), before);
    draw_figure_box(fine, f,
                    (FigureBox){ { SHORE_M + 1, CUT_Y_M, -1 }, 0.3f, 2, 1, 0, FIGURE_WOOD });
    const uint32_t both = grid_hash(fine);
    water_draw_side(&fixture->sim.terrain, f, &fixture->with_sea);
    CHECK(grid_hash(fine) != both);
}

/* red first, as in real water, and all of it more with every half metre */
TEST_F(Shore, colour_is_lost_with_the_depth) {
    add_post(fixture, (Vec2){ DEEP_X_M + 1, CUT_Y_M }, 2);
    draw_both(fixture);
    const Pair pair = { &fixture->with_sea.fine, &fixture->dry.fine, &fixture->frame, FINE_SCALE };
    const double shallow = kept_at(&pair, 0.2f), deep = kept_at(&pair, 1.0f);
    CHECK(shallow > 0.4 && shallow < 0.7);
    CHECK(deep > 0.2 && deep < shallow - 0.08);
}

/* the line of the bed is the ground's, and what the beach shows does not change */
TEST_F(Shore, bed_keeps_its_line) {
    draw_both(fixture);
    const Grid *wet = &fixture->with_sea.fine, *dry = &fixture->dry.fine;
    int32_t lines = 0, changed = 0;
    for (int32_t i = 0; i < wet->cols * wet->rows; i++) {
        if (dry->cells[i].glyph == '_' - GLYPH_FIRST && dry->depth_m[i] < CUT_Y_M + 0.2f) {
            lines++;
            changed += wet->cells[i].glyph != dry->cells[i].glyph;
        }
    }
    CHECK(lines > SCREEN_COLS);
    CHECK_INT(changed, 0);
}

/* a piece of the line of the waves lies before her at the height where the waves are beside her */
TEST_F(Shore, line_before_a_figure_joins_the_waves_beside_it) {
    add_post(fixture, (Vec2){ DEEP_X_M + 1, CUT_Y_M }, 2);
    draw_both(fixture);
    const Grid *world = &fixture->with_sea.world, *fine = &fixture->with_sea.fine;
    int32_t joined = 0, apart = 0;
    for (int32_t i = 0; i < fine->cols * fine->rows; i++) {
        if (fine->cells[i].glyph == GLYPH_BOX_H) {
            const int32_t row = i / fine->cols / FINE_SCALE;
            int32_t col = i % fine->cols / FINE_SCALE;
            while (col > 0 &&
                   fine->depth_m[i / fine->cols * fine->cols + col * FINE_SCALE] < DEPTH_FAR_M) {
                col--; /* out of the post */
            }
            const Cell beside = world->cells[col + row * world->cols];
            joined += beside.glyph == '~' - GLYPH_FIRST;
            apart += beside.glyph != '~' - GLYPH_FIRST;
        }
    }
    CHECK(joined > 5);
    CHECK_INT(apart, 0);
}

static bool shore_setup(Shore *fixture) {
    if (!sim_init(&fixture->sim, &(SimConfig){ .seed = 1 })) {
        return false;
    }
    ground_plane(&fixture->sim, -BED_SLOPE, SHORE_M, 0);
    const Vec3 look_at = { DEEP_X_M, CUT_Y_M, -1 };
    fixture->camera = (Camera){ look_at, look_at, CPM };
    fixture->scene = (ViewScene){
        .sim = &fixture->sim, .camera = &fixture->camera, .alpha = 1, .focus = look_at
    };
    return view_out_init(&fixture->with_sea, SCREEN_COLS, SCREEN_ROWS) &&
           view_out_init(&fixture->dry, SCREEN_COLS, SCREEN_ROWS);
}

static void shore_teardown(Shore *fixture) {
    view_out_free(&fixture->with_sea);
    view_out_free(&fixture->dry);
    sim_shutdown(&fixture->sim);
}

static void add_post(Shore *shore, Vec2 at, float height_m) {
    Sim *sim = &shore->sim;
    const Vec3 foot = { at.x, at.y, terrain_height(&sim->terrain, at.x, at.y) };
    const Shape shape = shape_post(foot, 0.3f, height_m);
    colliders_add_prop(&sim->colliders, &shape, &SURFACE_WOOD);
}

static void draw_both(Shore *shore) {
    shore->sim.terrain.sea_level_m = 0;
    view_draw(VIEW_SIDE, &shore->scene, &shore->with_sea);
    shore->sim.terrain.sea_level_m = TERRAIN_NO_SEA;
    view_draw(VIEW_SIDE, &shore->scene, &shore->dry);
    shore->frame = view_frame_make(VIEW_SIDE, &shore->scene, &shore->dry.world);
}

/* Rows that lie within a world cell of the surface belong to the line or to neither side. */
static Tally compare(const Pair *pair) {
    Tally t = { 0 };
    for (int32_t i = 0; i < pair->dry->cols * pair->dry->rows; i++) {
        if (!is_figure(pair, i)) {
            continue;
        }
        const Cell wet = pair->wet->cells[i], dry = pair->dry->cells[i];
        const float z = height_of_row(pair, i / pair->dry->cols), cell_m = CELL_ASPECT / CPM;
        const bool same = memcmp(&wet, &dry, sizeof wet) == 0;
        if (wet.glyph == GLYPH_BOX_H) {
            t.line++;
            t.wrong_line += fabsf(z) > cell_m;
        } else if (z > cell_m) {
            t.above++;
            t.wrong_above += !same;
        } else if (z < -cell_m) {
            t.below++;
            t.wrong_below += !is_mixed(wet, dry);
        }
    }
    return t;
}

static bool is_figure(const Pair *pair, int32_t i) {
    return pair->dry->cells[i].glyph != GLYPH_NONE &&
           pair->dry->depth_m[i] < CUT_Y_M + 0.5f * DEPTH_EPSILON_M;
}

static float height_of_row(const Pair *pair, int32_t row) {
    return pair->frame->origin.z -
           ((float)row + 0.5f) * pair->frame->z_per_row_m / (float)pair->scale;
}

/* the same glyph; bright parts are darker, and nothing is darker than the water */
static bool is_mixed(Cell wet, Cell dry) {
    const bool is_darker = dry.r < 60 || wet.r < dry.r * 0.6f;
    return wet.glyph == dry.glyph && is_darker && wet.b >= 10;
}

/* the part of the red that is left of the figures so deep under the surface */
static double kept_at(const Pair *pair, float deep_m) {
    double wet = 0, dry = 0;
    for (int32_t i = 0; i < pair->dry->cols * pair->dry->rows; i++) {
        const float z = height_of_row(pair, i / pair->dry->cols);
        if (is_figure(pair, i) && fabsf(z + deep_m) < CELL_ASPECT / CPM) {
            wet += pair->wet->cells[i].r;
            dry += pair->dry->cells[i].r;
        }
    }
    return dry > 0 ? wet / dry : 0;
}
