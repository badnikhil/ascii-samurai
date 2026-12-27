#include <stdio.h>
#include <string.h>

#include "check.h"

#include "glr_fixture.h"

static bool write_atlas_file(const char *path, const Atlas *atlas, size_t body_bytes);
static bool is_ink(const Atlas *atlas, uint8_t glyph, CellPos pixel);
static int32_t ink_in_row(const Atlas *atlas, uint8_t glyph, int32_t row);

/* the atlas file layout the baker writes and the loader reads: a boundary assumption,
 * pinned here */
TEST(atlas_file_round_trips_its_size_and_bits) {
    Atlas written = { 0 }, read = { 0 };
    const char *path = test_tmp_path("atlas.raw");
    size_t marked = (size_t)('#' - GLYPH_FIRST) * 6 + 4;
    if (CHECK(atlas_init(&written, 2, 3))) {
        written.bits[marked] = SOLID;
        CHECK(write_atlas_file(path, &written, (size_t)GLYPH_COUNT * 6));
        if (CHECK(atlas_load(&read, path))) {
            CHECK_INT(read.cw, 2);
            CHECK_INT(read.ch, 3);
            CHECK_INT(read.bits[marked], SOLID);
            CHECK_INT(read.bits[marked + 1], 0);
        }
    }
    atlas_free(&written);
    atlas_free(&read);
}

/* the atlases the game loads: a line of strokes has no gap from one cell to the next, and paper
 * has no ink */
TEST(baked_strokes_reach_both_edges_of_their_cell_and_paper_has_no_ink) {
    static const char *const PATHS[] = { "assets/atlas_3x6.raw", "assets/atlas_6x12.raw" };
    for (int32_t i = 0; i < 2; i++) {
        Atlas atlas = { 0 };
        if (CHECK(atlas_load(&atlas, PATHS[i]))) {
            const int32_t last_row = atlas.ch - 1;
            CHECK_INT(ink_in_row(&atlas, GLYPH_STROKE_BAR, 0), 2);
            CHECK_INT(ink_in_row(&atlas, GLYPH_STROKE_BAR, last_row), 2);
            CHECK(is_ink(&atlas, GLYPH_STROKE_SLASH, (CellPos){ 0, last_row }));
            CHECK(is_ink(&atlas, GLYPH_STROKE_SLASH, (CellPos){ atlas.cw - 1, 0 }));
            CHECK(is_ink(&atlas, GLYPH_STROKE_BACKSLASH, (CellPos){ 0, 0 }));
            CHECK(is_ink(&atlas, GLYPH_STROKE_BACKSLASH, (CellPos){ atlas.cw - 1, last_row }));
            for (int32_t row = 0; row < atlas.ch; row++) {
                CHECK(ink_in_row(&atlas, GLYPH_STROKE_SLASH, row) > 0);
                CHECK_INT(ink_in_row(&atlas, GLYPH_PAPER, row), 0);
            }
        }
        atlas_free(&atlas);
    }
}

TEST(atlas_file_cut_short_is_rejected) {
    Atlas written = { 0 }, read = { 0 };
    const char *path = test_tmp_path("short-atlas.raw");
    if (CHECK(atlas_init(&written, 2, 3))) {
        CHECK(write_atlas_file(path, &written, (size_t)GLYPH_COUNT * 6 - 1));
        CHECK(!atlas_load(&read, path));
    }
    atlas_free(&written);
    atlas_free(&read);
}

TEST(missing_atlas_file_is_rejected) {
    Atlas read = { 0 };
    CHECK(!atlas_load(&read, test_tmp_path("no-such-atlas.raw")));
    atlas_free(&read);
}

TEST(atlas_path_names_the_cell_size) {
    char path[64];
    atlas_path(6, 12, path, sizeof path);
    CHECK(strcmp(path, "assets/atlas_6x12.raw") == 0);
}

TEST(only_some_cell_sizes_are_baked) {
    CHECK(atlas_is_baked(6, 12));
    CHECK(atlas_is_baked(3, 6));
    CHECK(!atlas_is_baked(8, 12)); /* a size the settings allow */
}

/* body_bytes below the full size writes a truncated file */
static bool write_atlas_file(const char *path, const Atlas *atlas, size_t body_bytes) {
    FILE *f = fopen(path, "wb");
    if (!f) {
        return false;
    }
    uint32_t header[3] = { (uint32_t)atlas->cw, (uint32_t)atlas->ch, GLYPH_COUNT };
    bool written = fwrite("ATL1", 1, 4, f) == 4 && fwrite(header, 4, 3, f) == 3 &&
                   fwrite(atlas->bits, 1, body_bytes, f) == body_bytes;
    return fclose(f) == 0 && written;
}

static bool is_ink(const Atlas *atlas, uint8_t glyph, CellPos pixel) {
    return atlas->bits[(glyph * atlas->ch + pixel.row) * atlas->cw + pixel.col] != 0;
}

static int32_t ink_in_row(const Atlas *atlas, uint8_t glyph, int32_t row) {
    int32_t inked = 0;
    for (int32_t col = 0; col < atlas->cw; col++) {
        inked += is_ink(atlas, glyph, (CellPos){ col, row });
    }
    return inked;
}
