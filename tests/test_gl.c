#include "selftest.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "check.h"
#include "glr.h"
#include "platform.h"
#include "view.h"

#define TEST_FB_W 60                    /* a 10 x 3 grid of 6x12 cells */
#define TEST_FB_H 36
#define TEST_COLS 10
#define TEST_ROWS 3
#define CELL_PX 72
#define TEST_PPM "build/test-glyph.ppm"
#define TEST_ATLAS "build/test-atlas.raw"

typedef struct { int32_t lit, outside, wrong; } PixelCount;

static int32_t test_atlas_file_round_trip(void);
static int32_t test_gl_glyph_lights_its_cell(void);
static bool display_available(void);
static bool write_test_atlas(const Atlas *a);
static bool count_ppm_pixels(const char *path, PixelCount *out_count);

int32_t test_gl_run(void) { return test_atlas_file_round_trip() + test_gl_glyph_lights_its_cell(); }

/* the atlas file layout the baker writes and the loader reads: a boundary assumption, pinned here */
static int32_t test_atlas_file_round_trip(void) {
    int32_t failures = 0;
    Atlas written = { 0 }, read = { 0 };
    if (!atlas_init(&written, 2, 3)) {
        CHECK(false, "atlas_init");
        return failures;
    }
    written.bits[(size_t)('#' - GLYPH_FIRST) * 6 + 4] = 255;
    if (write_test_atlas(&written)) {
        CHECK(atlas_load(&read, TEST_ATLAS) && read.cw == 2 && read.ch == 3, "atlas loads with its dims");
        CHECK(read.bits && read.bits[(size_t)('#' - GLYPH_FIRST) * 6 + 4] == 255, "glyph bits survive");
        remove(TEST_ATLAS);
    } else {
        CHECK(false, "cannot write " TEST_ATLAS " (run make from the repo root)");
    }
    atlas_free(&written);
    atlas_free(&read);
    return failures;
}

/* the glyph pass on a hidden window: one '#' must light pixels only inside its own cell, in its colour */
static int32_t test_gl_glyph_lights_its_cell(void) {
    int32_t failures = 0;
    if (!display_available()) {
        puts("  gl picture: skipped (no display)");
        return failures;
    }
    Atlas world = { 0 }, fine = { 0 };
    ViewOut out = { 0 };
    bool opened = false;
    bool fixture = atlas_init(&world, 6, 12) && atlas_init(&fine, 3, 6) &&
                   view_out_init(&out, TEST_COLS - 1, TEST_ROWS - 1);
    if (!fixture) {
        CHECK(false, "gl test fixture");
        goto done;
    }
    memset(world.bits + (size_t)('#' - GLYPH_FIRST) * CELL_PX, 255, CELL_PX);   /* '#' = a solid block */
    grid_put(&out.world, (CellPos){ 3, 1 }, cell_of('#', (Rgb){ 10, 20, 30 }));
    PlatformConfig pc = { TEST_FB_W, TEST_FB_H, WINDOW_HIDDEN };
    GlrConfig gc = { TEST_FB_W, TEST_FB_H, out.world.cols, out.world.rows, out.fine.cols, out.fine.rows, true };
    opened = platform_open(pc);
    if (!opened || !glr_init(platform_gl_proc, gc, (AtlasPair){ &world, &fine })) {
        CHECK(false, "hidden GL window + offscreen renderer");
        goto done;
    }
    glr_draw(&out.world, &out.fine, (Vec2){ 0, 0 });
    CHECK(glr_read_ppm(TEST_PPM), "read back to ppm");
    PixelCount count;
    CHECK(count_ppm_pixels(TEST_PPM, &count), "ppm header and size");
    CHECK(count.lit == CELL_PX && count.outside == 0 && count.wrong == 0,
          "'#' lights exactly its own 6x12 cell in its colour");
    printf("  gl picture: %s\n", glr_renderer());
    remove(TEST_PPM);
    glr_shutdown();
done:
    if (opened) {
        platform_close();
    }
    view_out_free(&out);
    atlas_free(&world);
    atlas_free(&fine);
    return failures;
}

static bool display_available(void) { return getenv("DISPLAY") || getenv("WAYLAND_DISPLAY"); }

static bool write_test_atlas(const Atlas *a) {
    FILE *f = fopen(TEST_ATLAS, "wb");
    if (!f) {
        return false;
    }
    uint32_t header[3] = { (uint32_t)a->cw, (uint32_t)a->ch, GLYPH_COUNT };
    size_t n = (size_t)GLYPH_COUNT * (size_t)a->cw * (size_t)a->ch;
    bool ok = fwrite("ATL1", 1, 4, f) == 4 && fwrite(header, 4, 3, f) == 3 && fwrite(a->bits, 1, n, f) == n;
    return fclose(f) == 0 && ok;
}

/* counts non-black pixels: all, those outside cell (3, 1), those not in colour (10, 20, 30) */
static bool count_ppm_pixels(const char *path, PixelCount *out_count) {
    *out_count = (PixelCount){ 0, 0, 0 };
    FILE *f = fopen(path, "rb");
    if (!f) {
        return false;
    }
    char magic[3] = { 0 };
    int32_t w = 0, h = 0, maxval = 0;
    bool ok = fscanf(f, "%2s %d %d %d", magic, &w, &h, &maxval) == 4 && fgetc(f) != EOF;
    ok = ok && !strcmp(magic, "P6") && w == TEST_FB_W && h == TEST_FB_H;
    for (int32_t y = 0; ok && y < h; y++) {
        for (int32_t x = 0; x < w; x++) {
            int32_t r = fgetc(f), g = fgetc(f), b = fgetc(f);
            if (!r && !g && !b) {
                continue;
            }
            out_count->lit++;
            out_count->outside += x < 18 || x >= 24 || y < 12 || y >= 24;
            out_count->wrong += r != 10 || g != 20 || b != 30;
        }
    }
    fclose(f);
    return ok;
}
