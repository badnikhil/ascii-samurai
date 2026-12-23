#include "selftest.h"

#include <math.h>

#include "check.h"
#include "grid.h"
#include "rng.h"

#define EPS 1e-3f

static int32_t test_rng_is_repeatable(void);
static int32_t test_rng_unit_range(void);
static int32_t test_settings_parse_values(void);
static int32_t test_settings_reject_bad_lines(void);
static int32_t test_settings_missing_file_is_default(void);
static int32_t test_grid_put_stores_and_clips(void);
static int32_t test_grid_text_clips_at_edge(void);
static int32_t test_grid_hash_sees_change(void);
static int32_t test_grid_clear_resets_depth_and_flags(void);
static int32_t test_grid_nearer_write_wins_in_any_order(void);
static int32_t test_grid_nearer_write_replaces_flags(void);

int32_t test_core_run(void) {
    return test_rng_is_repeatable() + test_rng_unit_range() + test_settings_parse_values() +
           test_settings_reject_bad_lines() + test_settings_missing_file_is_default() +
           test_grid_put_stores_and_clips() + test_grid_text_clips_at_edge() +
           test_grid_hash_sees_change() + test_grid_clear_resets_depth_and_flags() +
           test_grid_nearer_write_wins_in_any_order() + test_grid_nearer_write_replaces_flags();
}

static int32_t test_rng_is_repeatable(void) {
    int32_t failures = 0;
    Rng a, b;
    rng_seed(&a, 7);
    rng_seed(&b, 7);
    bool same = true;
    for (int32_t i = 0; i < 1000; i++) {
        same = same && rng_u32(&a) == rng_u32(&b);
    }
    CHECK(same, "rng: the same seed gives the same sequence");
    return failures;
}

static int32_t test_rng_unit_range(void) {
    int32_t failures = 0;
    Rng r;
    rng_seed(&r, 3);
    bool in_range = true;
    for (int32_t i = 0; i < 1000; i++) {
        float f = rng_unit(&r);
        in_range = in_range && f >= 0 && f < 1;
    }
    CHECK(in_range, "rng_unit stays in [0, 1)");
    return failures;
}

static int32_t test_settings_parse_values(void) {
    int32_t failures = 0;
    Settings s;
    settings_defaults(&s);
    CHECK(settings_parse_line(&s, "# a comment\n") && settings_parse_line(&s, "\n"),
          "comments and blanks");
    CHECK(settings_parse_line(&s, "view=side\n") && s.view == VIEW_SIDE, "view=side");
    CHECK(settings_parse_line(&s, "combat=1") && s.combat, "combat toggle");
    CHECK(settings_parse_line(&s, "cells_per_metre=12.5") && fabsf(s.cells_per_metre - 12.5f) < EPS,
          "float");
    return failures;
}

static int32_t test_settings_reject_bad_lines(void) {
    int32_t failures = 0;
    Settings s;
    settings_defaults(&s);
    CHECK(!settings_parse_line(&s, "nosuchkey=1"), "unknown key is rejected");
    CHECK(!settings_parse_line(&s, "view=diagonal"), "unknown view is rejected");
    CHECK(!settings_parse_line(&s, "junk"), "a line without = is rejected");
    return failures;
}

static int32_t test_settings_missing_file_is_default(void) {
    int32_t failures = 0;
    Settings s;
    settings_defaults(&s);
    CHECK(settings_load(&s, "build/does-not-exist.cfg") && s.fb_w == 1920,
          "missing file keeps defaults");
    return failures;
}

static int32_t test_grid_put_stores_and_clips(void) {
    int32_t failures = 0;
    Grid g;
    if (!grid_init(&g, 4, 3)) {
        CHECK(false, "grid_init");
        return failures;
    }
    grid_put(&g, (CellPos){ 1, 2 }, cell_of('A', (Rgb){ 1, 2, 3 }));
    CHECK(g.cells[1 + 2 * 4].glyph == 'A' - GLYPH_FIRST && g.cells[1 + 2 * 4].b == 3,
          "stores glyph + colour");
    grid_put(&g, (CellPos){ 4, 0 }, cell_of('A', (Rgb){ 9, 9, 9 }));
    grid_put(&g, (CellPos){ -1, 0 }, cell_of('A', (Rgb){ 9, 9, 9 }));
    grid_put(&g, (CellPos){ 0, 3 }, cell_of('A', (Rgb){ 9, 9, 9 }));
    bool clipped = true;
    for (int32_t i = 0; i < 12; i++) {
        clipped = clipped && (i == 9 || g.cells[i].glyph == GLYPH_NONE);
    }
    CHECK(clipped, "out-of-range puts write nothing");
    CHECK(cell_of('\t', (Rgb){ 9, 9, 9 }).glyph == GLYPH_NONE, "a non-printable char is black");
    grid_free(&g);
    return failures;
}

static int32_t test_grid_text_clips_at_edge(void) {
    int32_t failures = 0;
    Grid g;
    if (!grid_init(&g, 4, 1)) {
        CHECK(false, "grid_init");
        return failures;
    }
    grid_text(&g, (CellPos){ 2, 0 }, "xyz", (Rgb){ 5, 5, 5 });
    CHECK(g.cells[2].glyph == 'x' - GLYPH_FIRST && g.cells[3].glyph == 'y' - GLYPH_FIRST,
          "text lands");
    grid_free(&g);
    return failures;
}

static int32_t test_grid_hash_sees_change(void) {
    int32_t failures = 0;
    Grid g;
    if (!grid_init(&g, 4, 3)) {
        CHECK(false, "grid_init");
        return failures;
    }
    uint32_t before = grid_hash(&g);
    grid_put(&g, (CellPos){ 0, 1 }, cell_of('!', (Rgb){ 0, 0, 0 }));
    CHECK(grid_hash(&g) != before, "one changed cell changes the hash");
    grid_free(&g);
    return failures;
}

static int32_t test_grid_clear_resets_depth_and_flags(void) {
    int32_t failures = 0;
    Grid g;
    if (!grid_init_with_depth(&g, 4, 3)) {
        CHECK(false, "grid_init_with_depth");
        return failures;
    }
    CellPos at = { 3, 2 };
    int32_t i = at.col + at.row * g.cols;
    grid_put_flagged(&g, at, 5.0f, (FlaggedCell){ cell_of('A', (Rgb){ 1, 2, 3 }), CELL_WATER });
    grid_clear(&g);
    CHECK(g.cells[i].glyph == GLYPH_NONE, "clear blanks the cell");
    CHECK(g.depth_m[i] == DEPTH_FAR_M, "clear sets the depth to DEPTH_FAR_M exactly");
    CHECK(g.flags[i] == 0, "clear drops the flags");
    grid_free(&g);
    return failures;
}

static int32_t test_grid_nearer_write_wins_in_any_order(void) {
    int32_t failures = 0;
    Grid g;
    if (!grid_init_with_depth(&g, 4, 3)) {
        CHECK(false, "grid_init_with_depth");
        return failures;
    }
    Cell near_cell = cell_of('N', (Rgb){ 1, 1, 1 }), far_cell = cell_of('F', (Rgb){ 2, 2, 2 });
    CellPos near_first = { 0, 0 }, far_first = { 1, 0 };
    grid_put_depth(&g, near_first, 2.0f, near_cell);
    grid_put_depth(&g, near_first, 7.0f, far_cell);
    grid_put_depth(&g, far_first, 7.0f, far_cell);
    grid_put_depth(&g, far_first, 2.0f, near_cell);
    CHECK(g.cells[0].glyph == near_cell.glyph && g.depth_m[0] == 2.0f, "near then far: near stays");
    CHECK(g.cells[1].glyph == near_cell.glyph && g.depth_m[1] == 2.0f, "far then near: near wins");
    grid_put_depth(&g, (CellPos){ 4, 0 }, 1.0f, near_cell);
    grid_put_depth(&g, (CellPos){ 0, -1 }, 1.0f, near_cell);
    CHECK(g.depth_m[4] == DEPTH_FAR_M, "a write off the right edge does not wrap to the next row");
    grid_free(&g);
    return failures;
}

static int32_t test_grid_nearer_write_replaces_flags(void) {
    int32_t failures = 0;
    Grid g;
    if (!grid_init_with_depth(&g, 2, 1)) {
        CHECK(false, "grid_init_with_depth");
        return failures;
    }
    Cell cell = cell_of('~', (Rgb){ 1, 1, 1 });
    grid_put_flagged(&g, (CellPos){ 0, 0 }, 9.0f, (FlaggedCell){ cell, CELL_WATER | CELL_WET });
    grid_put_depth(&g, (CellPos){ 0, 0 }, 3.0f, cell);
    CHECK(g.flags[0] == 0, "an unflagged nearer cell does not inherit the flags behind it");
    grid_put_flagged(&g, (CellPos){ 1, 0 }, 9.0f, (FlaggedCell){ cell, CELL_WATER });
    grid_put_flagged(&g, (CellPos){ 1, 0 }, 12.0f, (FlaggedCell){ cell, CELL_EMISSIVE });
    CHECK(g.flags[1] == CELL_WATER, "a farther write changes neither the cell nor its flags");
    grid_free(&g);
    return failures;
}
