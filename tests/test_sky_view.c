/* where the sky lies on the screen, and how a glyph is put there */
#include "check.h"

#include <math.h>

#include "sky_view.h"

#define COLS 21
#define ROWS 11
#define NEAR_M 1.0f
#define FAR_M 9.0f

typedef struct {
    Grid grid;
} Sky;

static bool sky_setup(Sky *fixture);
static void sky_teardown(Sky *fixture);
static ScreenPos seen_at(float altitude_deg, float azimuth_deg);
static Cell cell_at(const Sky *sky, int32_t col, int32_t row);

FIXTURE(Sky, sky_setup, sky_teardown)

static const Rgb WHITE = { 255, 255, 255 };
static const SkyFrame FRAME = { 160, 65, 160 };

/* 320 columns on the screen and one spare; 0.72 of 91 rows is 65.5 */
TEST(sky_has_its_horizon_on_the_ground_and_east_and_west_on_the_edges) {
    const ViewFrame f = { .cols = 321, .rows = 91 };
    const SkyFrame sky = sky_frame_of(&f);
    CHECK_NEAR(sky.col, 160, 0.0);
    CHECK_NEAR(sky.row, 65, 0.0);
    CHECK_NEAR(sky.cols_per_unit, 160, 0.0);
}

/* stereographic: tan(angle / 2) half-widths from due north; a row counts two columns */
TEST(directions_land_where_the_projection_says) {
    const ScreenPos north = seen_at(0, 0), east = seen_at(0, 90), west = seen_at(0, -90);
    const ScreenPos pole = seen_at(35, 0), zenith = seen_at(90, 0);
    CHECK_NEAR(north.col, 160, 1e-3);
    CHECK_NEAR(north.row, 65, 1e-3);
    CHECK_NEAR(east.col, 320, 1e-3);
    CHECK_NEAR(east.row, 65, 1e-3);
    CHECK_NEAR(west.col, 0, 1e-3);
    CHECK_NEAR(pole.col, 160, 1e-3);
    CHECK_NEAR(pole.row, 65 - 80 * 0.315299, 1e-3); /* tan 17.5 */
    CHECK_NEAR(zenith.row, 65 - 80, 1e-3);
}

/* a degree up and a degree along at 40 degrees up and 50 east are the same length on the screen */
TEST(groups_of_stars_keep_their_shape) {
    const float cos_altitude = cosf(40 * PI_F / 180);
    const ScreenPos at = seen_at(40, 50), up = seen_at(41, 50), along = seen_at(40, 51);
    const float up_cols = hypotf(up.col - at.col, 2 * (up.row - at.row));
    const float along_cols = hypotf(along.col - at.col, 2 * (along.row - at.row));
    CHECK_REL(along_cols, up_cols * cos_altitude, 0.01);
}

TEST_F(Sky, glyph_keeps_its_offset_in_sixths_and_twelfths) {
    sky_put(&fixture->grid, (ScreenPos){ 4.5f, 2.76f, FAR_M }, cell_of('+', WHITE));
    CHECK_INT(cell_at(fixture, 4, 2).glyph, '+' - GLYPH_FIRST);
    CHECK_INT(fixture->grid.flags[4 + 2 * COLS], 9 * 6 + 3);
}

TEST_F(Sky, cells_a_glyph_lies_over_are_marked) {
    sky_put(&fixture->grid, (ScreenPos){ 4.5f, 2.5f, FAR_M }, cell_of('+', WHITE));
    CHECK_INT(cell_at(fixture, 5, 2).glyph, GLYPH_REACHED);
    CHECK_INT(cell_at(fixture, 4, 3).glyph, GLYPH_REACHED);
    CHECK_INT(cell_at(fixture, 5, 3).glyph, GLYPH_REACHED);
    CHECK_INT(cell_at(fixture, 3, 2).glyph, GLYPH_NONE);
    sky_put(&fixture->grid, (ScreenPos){ 5.0f, 3.0f, FAR_M }, cell_of('*', WHITE));
    CHECK_INT(cell_at(fixture, 5, 3).glyph, '*' - GLYPH_FIRST); /* a mark takes no place */
}

/* the second is kept in the cell to the left, the third in the one above, the fourth in the one to
 * the left of that; the fifth is dropped */
TEST_F(Sky, four_glyphs_can_begin_in_one_cell) {
    sky_put(&fixture->grid, (ScreenPos){ 4.0f, 2.0f, FAR_M }, cell_of('*', WHITE));
    sky_put(&fixture->grid, (ScreenPos){ 4.5f, 2.0f, FAR_M }, cell_of('+', WHITE));
    sky_put(&fixture->grid, (ScreenPos){ 4.0f, 2.25f, FAR_M }, cell_of('.', WHITE));
    sky_put(&fixture->grid, (ScreenPos){ 4.5f, 2.25f, FAR_M }, cell_of('o', WHITE));
    sky_put(&fixture->grid, (ScreenPos){ 4.2f, 2.0f, FAR_M }, cell_of('x', WHITE));
    CHECK_INT(cell_at(fixture, 4, 2).glyph, '*' - GLYPH_FIRST);
    CHECK_INT(cell_at(fixture, 3, 2).glyph, '+' - GLYPH_FIRST);
    CHECK_INT(fixture->grid.flags[3 + 2 * COLS], 72 + 3);
    CHECK_INT(cell_at(fixture, 4, 1).glyph, '.' - GLYPH_FIRST);
    CHECK_INT(fixture->grid.flags[4 + 1 * COLS], 2 * 72 + 3 * 6);
    CHECK_INT(cell_at(fixture, 3, 1).glyph, 128 + 'o' - GLYPH_FIRST);
    CHECK_INT(fixture->grid.flags[3 + 1 * COLS], 3 * 6 + 3);
}

TEST_F(Sky, nearer_glyph_takes_the_cell) {
    sky_put(&fixture->grid, (ScreenPos){ 4.0f, 2.0f, FAR_M }, cell_of('*', WHITE));
    sky_put(&fixture->grid, (ScreenPos){ 4.0f, 2.0f, NEAR_M }, cell_of('/', WHITE));
    CHECK_INT(cell_at(fixture, 4, 2).glyph, '/' - GLYPH_FIRST);
    CHECK_INT(cell_at(fixture, 3, 2).glyph, GLYPH_NONE);
}

/* the sanitizer build sees a write outside; here nothing may be written at all */
TEST_F(Sky, glyphs_off_the_screen_write_nothing) {
    const uint32_t empty = grid_hash(&fixture->grid);
    const float cols = COLS - 1, rows = ROWS - 1; /* the spare ones are off the screen */
    const ScreenPos outside[] = {
        { -0.1f, 2, FAR_M }, { cols, 2, FAR_M }, { 4, -0.1f, FAR_M }, { 4, rows, FAR_M }
    };
    for (int32_t i = 0; i < 4; i++) {
        sky_put(&fixture->grid, outside[i], cell_of('*', WHITE));
    }
    CHECK_INT(grid_hash(&fixture->grid), empty);
    sky_put(&fixture->grid, (ScreenPos){ cols - 0.1f, rows - 0.1f, FAR_M }, cell_of('*', WHITE));
    CHECK_INT(cell_at(fixture, COLS - 2, ROWS - 2).glyph, '*' - GLYPH_FIRST);
}

/* no cell to the left of the first column or above the first row */
TEST_F(Sky, crowded_edges_of_the_screen_keep_what_they_can) {
    for (int32_t i = 0; i < 5; i++) {
        sky_put(&fixture->grid, (ScreenPos){ 0, 0, FAR_M }, cell_of('*', WHITE));
        sky_put(&fixture->grid, (ScreenPos){ 0, 5, FAR_M }, cell_of('*', WHITE));
        sky_put(&fixture->grid, (ScreenPos){ 9, 0, FAR_M }, cell_of('*', WHITE));
    }
    int32_t kept = 0;
    for (int32_t i = 0; i < COLS * ROWS; i++) {
        const uint8_t glyph = fixture->grid.cells[i].glyph;
        kept += glyph != GLYPH_NONE && glyph != GLYPH_REACHED;
    }
    CHECK_INT(kept, 1 + 2 + 2); /* the corner; and the one above; and the one to the left */
}

static bool sky_setup(Sky *fixture) {
    return grid_init_with_depth(&fixture->grid, COLS, ROWS);
}

static void sky_teardown(Sky *fixture) {
    grid_free(&fixture->grid);
}

static ScreenPos seen_at(float altitude_deg, float azimuth_deg) {
    const float altitude = altitude_deg * PI_F / 180;
    const float azimuth = azimuth_deg * PI_F / 180;
    const Vec3 toward = { cosf(altitude) * sinf(azimuth), cosf(altitude) * cosf(azimuth),
                          sinf(altitude) };
    return sky_project(FRAME, toward, FAR_M);
}

static Cell cell_at(const Sky *sky, int32_t col, int32_t row) {
    return sky->grid.cells[col + row * sky->grid.cols];
}
