/* what the ground is made of, and the looks of its cells: the rule, the papers, the patterns */
#include "check.h"

#include <math.h>

#include "rgbf.h"
#include "view.h"
#include "view_grounds.h"
#include "view_topdown.h"

#define CPM 16.0f
#define COLS GROUND_LOOK_COLS

static const LookLattice FINE = { 1 / CPM, CELL_ASPECT / CPM, { 0, 0 } };

typedef struct { /* a plane, in a row of cells and its neighbours */
    float height_m[3][COLS + 2], stream_root_m[COLS];
} Plane;

static void lay_plane(Plane *plane, LookSpan span, Vec2 rise, float at_origin_m);
static void looks_of(const Plane *plane, float sea_level_m, LookSpan span, LookCode *out_codes);
static int32_t paper_kind(LookCode code);
static int32_t mark_of(LookCode code);

TEST(material_follows_height_slope_and_streams) {
    static const struct {
        GroundPlace place;
        GroundMaterial material;
    } PLACES[] = {
        { { 5, 0.1f, 10 }, GROUND_EARTH },    { { INFINITY, 0, 0 }, GROUND_EARTH },
        { { 0.7f, 0.1f, 10 }, GROUND_SAND },  { { 0.1f, 0.1f, 10 }, GROUND_WET_SAND },
        { { -3, 0.1f, 0 }, GROUND_WET_SAND }, { { 20, 0.7f, 10 }, GROUND_ROCK },
        { { 0.1f, 0.7f, 10 }, GROUND_ROCK },  { { 5, 0.1f, 30 }, GROUND_PEBBLES },
        { { 5, 0.7f, 30 }, GROUND_PEBBLES }, /* a stream has washed its stones over the rock */
    };
    for (int32_t i = 0; i < 9; i++) {
        CHECK_INT(ground_material_at(PLACES[i].place), PLACES[i].material);
    }
}

TEST(soil_thins_out_on_slopes_until_the_rock_is_bare) {
    CHECK_NEAR(ground_soil_m((GroundPlace){ 5, 0, 0 }), 1.6, 1e-6);
    CHECK_NEAR(ground_soil_m((GroundPlace){ 5, 0.3f, 0 }), 1.6, 1e-6);
    CHECK_NEAR(ground_soil_m((GroundPlace){ 5, 0.45f, 0 }), 0.8, 1e-6);
    CHECK_NEAR(ground_soil_m((GroundPlace){ 5, 0.7f, 0 }), 0, 0);
}

/* A crumb is brighter ink on the same paper, or every crumb would lie in a box of its own. All
 * marks of earth, at every shade that a slope can have. */
TEST(marks_of_earth_lie_on_one_paper) {
    static GroundPalette palette;
    ground_palette_make(&palette);
    for (int32_t shade = 12; shade < 50; shade++) {
        Grid plain = { .cols = 1, .rows = 1 };
        FlaggedCell cell = palette.cells[(GROUND_EARTH * GROUND_MARKS) * GROUND_SHADES + shade];
        plain.cells = &cell.cell;
        plain.flags = &cell.flags;
        const Rgbf want = paper_of(&plain, 0);
        CHECK_REL(want.r, 0.0060 * pow(2, (shade - 32) / 10.0), 0.04);
        for (int32_t mark = 1; mark <= MARK_PEBBLE; mark++) {
            cell = palette.cells[(GROUND_EARTH * GROUND_MARKS + mark) * GROUND_SHADES + shade];
            const Rgbf seen = paper_of(&plain, 0);
            CHECK_REL(seen.r, want.r, 0.06);
            CHECK_REL(seen.g, want.g, 0.06);
            CHECK(cell.cell.glyph != GLYPH_PAPER);
        }
    }
}

/* a cell looks the same whichever cells it is worked out with, so there is no seam */
TEST(looks_do_not_depend_on_where_a_span_begins) {
    int32_t differing = 0;
    for (int32_t row = -5000; row < -4980; row++) {
        const LookSpan whole = { 7990, row, 100, 1 }, part = { 8033, row, 57, 1 };
        Plane plane;
        LookCode all[COLS], some[COLS];
        lay_plane(&plane, whole, (Vec2){ 0.62f, 0.1f }, -340); /* rock, earth and streams of 0 */
        looks_of(&plane, TERRAIN_NO_SEA, whole, all);
        lay_plane(&plane, part, (Vec2){ 0.62f, 0.1f }, -340);
        looks_of(&plane, TERRAIN_NO_SEA, part, some);
        for (int32_t i = 0; i < part.count; i++) {
            differing += all[i + 43] != some[i];
        }
    }
    CHECK_INT(differing, 0);
}

/* A crack is found by looking at the row to the south. Row after row with one memory, and every row
 * on its own, which works its southern neighbour out: the same rock. */
TEST(cracks_do_not_depend_on_the_row_that_was_drawn_before) {
    int32_t differing = 0, cracks = 0;
    LookMemory going_north = { .row = INT32_MIN };
    for (int32_t row = -400; row > -500; row--) {
        const LookSpan span = { 700, row, COLS, 1 };
        Plane plane;
        LookCode in_order[COLS], alone[COLS];
        lay_plane(&plane, span, (Vec2){ 0.9f, 0 }, 0);
        const LookRelief relief = { plane.height_m[0], plane.height_m[1], plane.height_m[2],
                                    plane.stream_root_m };
        ground_look_row(&FINE, TERRAIN_NO_SEA, span, &relief, &going_north, in_order);
        looks_of(&plane, TERRAIN_NO_SEA, span, alone);
        for (int32_t i = 0; i < COLS; i++) {
            differing += in_order[i] != alone[i];
            cracks += mark_of(alone[i]) >= MARK_CRACK && mark_of(alone[i]) < MARK_CRACK + 4;
        }
    }
    CHECK_INT(differing, 0);
    CHECK(cracks > 1000);
}

/* Ground that climbs a quarter metre per metre to the east crosses half a metre every 2 m, 32
 * columns: there and nowhere else stands a line, upright because the slope lies across it. */
TEST(height_lines_stand_every_half_metre_of_height) {
    int32_t lines = 0, elsewhere = 0, others = 0;
    for (int32_t row = -900; row < -700; row++) {
        const LookSpan span = { 1600, row, COLS, 1 };
        Plane plane;
        LookCode codes[COLS];
        lay_plane(&plane, span, (Vec2){ 0.25f, 0 }, 0);
        looks_of(&plane, TERRAIN_NO_SEA, span, codes);
        for (int32_t i = 0; i < COLS; i++) {
            const bool is_line = mark_of(codes[i]) >= MARK_CONTOUR;
            lines += is_line;
            elsewhere += is_line && (i + 1) % 32 != 0;
            others += is_line && mark_of(codes[i]) != MARK_CONTOUR + 2;
        }
    }
    CHECK(lines > 400); /* of 800: the noise breaks them up */
    CHECK_INT(elsewhere, 0);
    CHECK_INT(others, 0);
}

/* Up a column of level sand every ripple begins once, in half a metre or 4 rows: the marks go from
 * 0 at one crest to 7 before the next. The noise that bends them is 0 on average. */
TEST(sand_has_two_ripples_a_metre) {
    int32_t begun = 0, pairs = 0;
    LookCode codes[2][COLS];
    for (int32_t row = -1000; row > -3000; row--) {
        const LookSpan span = { 5000, row, COLS, 1 };
        Plane plane;
        LookCode *here = codes[row & 1], *south = codes[~row & 1];
        lay_plane(&plane, span, (Vec2){ 0, 0 }, 0.7f);
        looks_of(&plane, 0, span, here);
        for (int32_t i = 0; row < -1000 && i < COLS; i++) {
            CHECK_INT(paper_kind(here[i]), GROUND_SAND);
            if (mark_of(here[i]) < MARK_FLAT_SAND && mark_of(south[i]) < MARK_FLAT_SAND) {
                pairs++;
                begun += mark_of(here[i]) < mark_of(south[i]);
            }
        }
    }
    CHECK_REL((float)begun / (float)pairs, 0.25, 0.12);
}

/* A stream that runs across the posts from corner to corner: its bed is there in every row, not
 * wider than 3 m, and does not break between the posts. */
TEST(stream_bed_is_an_unbroken_band_of_pebbles) {
    static Sim sim;
    ground_level(&sim, 5);
    Terrain *t = &sim.terrain;
    REQUIRE(t->catchment || terrain_add_catchments(t));
    for (int32_t i = 20; i < 100; i++) {
        t->catchment[i + i * t->posts_x] = (uint16_t)(120 * CATCHMENT_STEPS_PER_M);
    }
    ViewOut out;
    REQUIRE(view_out_init(&out, 320, 90));
    const Vec3 at = { 60, 60 - 5 * OBLIQUE_Z, 5 };
    const Camera camera = { at, at, CPM };
    const ViewScene scene = { .sim = &sim, .camera = &camera, .alpha = 1, .focus = at };
    view_draw(VIEW_TOPDOWN, &scene, &out);
    const GroundSheet *sheet = &out.ground_sheet;
    int32_t dry_rows = 0, widest = 0;
    for (int32_t row = sheet->known.row0 + 1; row < sheet->known.row1 - 1; row++) {
        int32_t pebbles = 0;
        for (int32_t col = sheet->known.col0; col < sheet->known.col1; col++) {
            const LookCode code = sheet->code[ground_sheet_index(sheet, col, row)];
            pebbles += paper_kind(code) == GROUND_PEBBLES;
        }
        dry_rows += pebbles == 0;
        widest = pebbles > widest ? pebbles : widest;
    }
    CHECK_INT(dry_rows, 0);
    CHECK(widest <= 3 * 16);
    view_out_free(&out);
}

static void lay_plane(Plane *plane, LookSpan span, Vec2 rise, float at_origin_m) {
    for (int32_t i = 0; i < 3 * (COLS + 2); i++) {
        const float x = look_x(&FINE, span.col - 1 + i % (COLS + 2));
        const float y = look_y(&FINE, span.row + 1 - i / (COLS + 2));
        plane->height_m[i / (COLS + 2)][i % (COLS + 2)] = at_origin_m + rise.x * x + rise.y * y;
    }
    for (int32_t i = 0; i < COLS; i++) {
        plane->stream_root_m[i] = 0;
    }
}

static void looks_of(const Plane *plane, float sea_level_m, LookSpan span, LookCode *out_codes) {
    const LookRelief relief = { plane->height_m[0], plane->height_m[1], plane->height_m[2],
                                plane->stream_root_m };
    LookMemory memory = { .row = INT32_MIN };
    ground_look_row(&FINE, sea_level_m, span, &relief, &memory, out_codes);
}

static int32_t paper_kind(LookCode code) {
    return (int32_t)code / (GROUND_MARKS * GROUND_SHADES);
}

static int32_t mark_of(LookCode code) {
    return (int32_t)code / GROUND_SHADES % GROUND_MARKS;
}
