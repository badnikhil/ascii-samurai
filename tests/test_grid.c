#include "check.h"

#include "grid.h"

#define COLS 4
#define ROWS 3

typedef struct {
    Grid grid;
} SmallGrid;
typedef struct { /* the same with the depth and flag planes */
    Grid grid;
} DeepGrid;

static const Rgb INK = { 1, 2, 3 };
static const uint8_t OTHER_FLAG = 0x80; /* the grid stores any bit, named or not */

static bool small_grid_setup(SmallGrid *fixture);
static bool deep_grid_setup(DeepGrid *fixture);
static void deep_grid_teardown(DeepGrid *fixture);
static void small_grid_teardown(SmallGrid *fixture);
static int32_t inked_cells(const Grid *grid);

FIXTURE(SmallGrid, small_grid_setup, small_grid_teardown)
FIXTURE(DeepGrid, deep_grid_setup, deep_grid_teardown)

TEST_F(SmallGrid, new_grid_is_black) {
    CHECK_INT(inked_cells(&fixture->grid), 0);
}

TEST_F(SmallGrid, put_stores_the_glyph_index_and_the_colour) {
    grid_put(&fixture->grid, (CellPos){ 1, 2 }, cell_of('A', INK));
    Cell stored = fixture->grid.cells[1 + 2 * COLS];
    CHECK_INT(stored.glyph, 'A' - GLYPH_FIRST);
    CHECK_INT(stored.r, INK.r);
    CHECK_INT(stored.g, INK.g);
    CHECK_INT(stored.b, INK.b);
    CHECK_INT(inked_cells(&fixture->grid), 1);
}

TEST_F(SmallGrid, put_outside_the_grid_writes_nothing) {
    grid_put(&fixture->grid, (CellPos){ COLS, 0 }, cell_of('A', INK));
    grid_put(&fixture->grid, (CellPos){ -1, 0 }, cell_of('A', INK));
    grid_put(&fixture->grid, (CellPos){ 0, ROWS }, cell_of('A', INK));
    grid_put(&fixture->grid, (CellPos){ 0, -1 }, cell_of('A', INK));
    CHECK_INT(inked_cells(&fixture->grid), 0);
}

TEST_F(SmallGrid, text_lands_left_to_right_from_its_start) {
    grid_text(&fixture->grid, (CellPos){ 1, 0 }, "xy", INK);
    CHECK_INT(fixture->grid.cells[1].glyph, 'x' - GLYPH_FIRST);
    CHECK_INT(fixture->grid.cells[2].glyph, 'y' - GLYPH_FIRST);
}

TEST_F(SmallGrid, text_is_cut_at_the_right_edge_and_does_not_wrap) {
    grid_text(&fixture->grid, (CellPos){ COLS - 2, 0 }, "xyz", INK);
    CHECK_INT(inked_cells(&fixture->grid), 2);
    CHECK_INT(fixture->grid.cells[COLS].glyph, GLYPH_NONE);
}

TEST_F(SmallGrid, clear_blacks_every_cell) {
    grid_text(&fixture->grid, (CellPos){ 0, 1 }, "abcd", INK);
    grid_clear(&fixture->grid);
    CHECK_INT(inked_cells(&fixture->grid), 0);
}

TEST_F(SmallGrid, hash_changes_when_one_cell_changes) {
    uint32_t before = grid_hash(&fixture->grid);
    grid_put(&fixture->grid, (CellPos){ 0, 1 }, cell_of('!', INK));
    CHECK(grid_hash(&fixture->grid) != before);
}

TEST_F(SmallGrid, hash_changes_when_the_last_cell_changes) {
    uint32_t before = grid_hash(&fixture->grid);
    grid_put(&fixture->grid, (CellPos){ COLS - 1, ROWS - 1 }, cell_of(' ', INK));
    CHECK(grid_hash(&fixture->grid) != before);
}

TEST_F(SmallGrid, hash_is_the_same_for_the_same_cells) {
    grid_put(&fixture->grid, (CellPos){ 2, 1 }, cell_of('!', INK));
    uint32_t first = grid_hash(&fixture->grid);
    grid_clear(&fixture->grid);
    grid_put(&fixture->grid, (CellPos){ 2, 1 }, cell_of('!', INK));
    CHECK_INT(grid_hash(&fixture->grid), first);
}

TEST_F(DeepGrid, clear_resets_depth_and_flags) {
    Grid *g = &fixture->grid;
    int32_t last = COLS * ROWS - 1;
    grid_put_flagged(g, (CellPos){ COLS - 1, ROWS - 1 }, 5.0f,
                     (FlaggedCell){ cell_of('A', INK), CELL_GHOST });
    CHECK_INT(g->flags[last], CELL_GHOST);
    grid_clear(g);
    CHECK_INT(g->cells[last].glyph, GLYPH_NONE);
    CHECK(g->depth_m[last] == DEPTH_FAR_M);
    CHECK_INT(g->flags[last], 0);
}

TEST_F(DeepGrid, nearer_write_wins_in_any_order) {
    Grid *g = &fixture->grid;
    Cell near_cell = cell_of('N', INK), far_cell = cell_of('F', INK);
    CellPos near_first = { 0, 0 }, far_first = { 1, 0 };
    grid_put_depth(g, near_first, 2.0f, near_cell);
    grid_put_depth(g, near_first, 7.0f, far_cell);
    grid_put_depth(g, far_first, 7.0f, far_cell);
    grid_put_depth(g, far_first, 2.0f, near_cell);
    for (int32_t i = 0; i < 2; i++) {
        CHECK_INT(g->cells[i].glyph, near_cell.glyph);
        CHECK_NEAR(g->depth_m[i], 2.0, 0.0);
    }
}

TEST_F(DeepGrid, depth_write_outside_the_grid_does_not_wrap) {
    Grid *g = &fixture->grid;
    grid_put_depth(g, (CellPos){ COLS, 0 }, 1.0f, cell_of('N', INK));
    grid_put_depth(g, (CellPos){ 0, -1 }, 1.0f, cell_of('N', INK));
    CHECK(g->depth_m[COLS] == DEPTH_FAR_M);
    CHECK_INT(inked_cells(g), 0);
}

TEST_F(DeepGrid, nearer_write_replaces_the_flags_and_a_farther_one_leaves_them) {
    Grid *g = &fixture->grid;
    Cell cell = cell_of('~', INK);
    grid_put_flagged(g, (CellPos){ 0, 0 }, 9.0f, (FlaggedCell){ cell, CELL_GHOST | OTHER_FLAG });
    grid_put_depth(g, (CellPos){ 0, 0 }, 3.0f, cell);
    CHECK_INT(g->flags[0], 0);
    grid_put_flagged(g, (CellPos){ 1, 0 }, 9.0f, (FlaggedCell){ cell, CELL_GHOST });
    grid_put_flagged(g, (CellPos){ 1, 0 }, 12.0f, (FlaggedCell){ cell, OTHER_FLAG });
    CHECK_INT(g->flags[1], CELL_GHOST);
}

/* grass before a hill, in either order: the hill still fills the cell, and nothing else is kept */
TEST_F(DeepGrid, solid_cell_stays_solid_behind_something_thin) {
    Grid *g = &fixture->grid;
    FlaggedCell hill = { cell_of(':', INK), (uint8_t)(CELL_SOLID | CELL_EMISSIVE | cell_paper(9)) };
    Cell blade = cell_of('|', INK);
    grid_put_flagged(g, (CellPos){ 0, 0 }, 9.0f, hill);
    grid_put_depth(g, (CellPos){ 0, 0 }, 3.0f, blade);
    grid_put_depth(g, (CellPos){ 1, 0 }, 3.0f, blade);
    grid_put_flagged(g, (CellPos){ 1, 0 }, 9.0f, hill);
    for (int32_t i = 0; i < 2; i++) {
        CHECK_INT(g->cells[i].glyph, blade.glyph);
        CHECK_INT(g->flags[i], CELL_SOLID);
    }
}

TEST(non_printable_character_becomes_the_black_glyph) {
    CHECK_INT(cell_of('\t', INK).glyph, GLYPH_NONE);
    CHECK_INT(cell_of(' ', INK).glyph, GLYPH_NONE);
}

TEST(printable_ascii_maps_to_its_offset_from_space) {
    CHECK_INT(cell_of('!', INK).glyph, 1);
    CHECK_INT(cell_of('~', INK).glyph, GLYPH_ASCII_COUNT - 1);
}

TEST(character_past_printable_ascii_becomes_the_black_glyph) {
    CHECK_INT(cell_of((char)('~' + 1), INK).glyph, GLYPH_NONE);
}

static bool small_grid_setup(SmallGrid *fixture) {
    return grid_init(&fixture->grid, COLS, ROWS);
}

static bool deep_grid_setup(DeepGrid *fixture) {
    return grid_init_with_depth(&fixture->grid, COLS, ROWS);
}

static void deep_grid_teardown(DeepGrid *fixture) {
    grid_free(&fixture->grid);
}

static void small_grid_teardown(SmallGrid *fixture) {
    grid_free(&fixture->grid);
}

static int32_t inked_cells(const Grid *grid) {
    int32_t inked = 0;
    for (int32_t i = 0; i < grid->cols * grid->rows; i++) {
        inked += grid->cells[i].glyph != GLYPH_NONE;
    }
    return inked;
}

TEST(text_leaves_the_cell_under_a_space_as_it_is) {
    Grid grid;
    REQUIRE(grid_init(&grid, 3, 1));
    grid_put(&grid, (CellPos){ 1, 0 }, cell_glyph(GLYPH_PLATE, (Rgb){ 0, 0, 0 }));
    grid_text(&grid, (CellPos){ 0, 0 }, "a b", (Rgb){ 5, 5, 5 });
    CHECK_INT(grid.cells[0].glyph, 'a' - GLYPH_FIRST);
    CHECK_INT(grid.cells[1].glyph, GLYPH_PLATE);
    CHECK_INT(grid.cells[2].glyph, 'b' - GLYPH_FIRST);
    grid_free(&grid);
}
