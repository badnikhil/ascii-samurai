#include "check.h"

#include "grid.h"

#define COLS 4
#define ROWS 3

typedef struct {
    Grid grid;
} SmallGrid;

static const Rgb INK = { 1, 2, 3 };

static bool small_grid_setup(SmallGrid *fixture);
static void small_grid_teardown(SmallGrid *fixture);
static int32_t inked_cells(const Grid *grid);

FIXTURE(SmallGrid, small_grid_setup, small_grid_teardown)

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
