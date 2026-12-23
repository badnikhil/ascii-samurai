#include "selftest.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "check.h"
#include "glr.h"
#include "platform.h"
#include "view.h"

#define TEST_FB_W 60 /* a 10 x 3 grid of 6x12 cells */
#define TEST_FB_H 36
#define TEST_COLS 10
#define TEST_ROWS 3
#define CELL_W 6
#define CELL_H 12
#define CELL_PX (CELL_W * CELL_H)
#define INK_COL 3 /* the one inked cell */
#define INK_ROW 1
#define TEST_PPM "build/test-glyph.ppm"
#define TEST_ATLAS "build/test-atlas.raw"

typedef struct {
    int32_t lit, outside, wrong;
} PixelCount;
static const Rgb INK = { 10, 20, 30 };

static int32_t test_atlas_file_round_trip(void);
static int32_t test_only_baked_cell_sizes_have_an_atlas(void);
static int32_t test_gl_glyph_lights_its_cell(void);
static bool display_available(void);
static bool write_test_atlas(const Atlas *a);
static bool open_hidden_renderer(const Atlas *world, const Atlas *fine, const ViewOut *out);
static bool count_ppm_pixels(const char *path, PixelCount *out_count);
static GlrFrame test_frame(const Atlas *world, const Atlas *fine, const ViewOut *out);
static int32_t check_ink_lands_in_its_cell(const Atlas *world, const Atlas *fine,
                                           const ViewOut *out);

int32_t test_gl_run(void) {
    return test_atlas_file_round_trip() + test_only_baked_cell_sizes_have_an_atlas() +
           test_gl_glyph_lights_its_cell();
}

/* the atlas file layout the baker writes and the loader reads: a boundary
 * assumption, pinned here */
static int32_t test_atlas_file_round_trip(void) {
    int32_t failures = 0;
    Atlas written = { 0 }, read = { 0 };
    if (!atlas_init(&written, 2, 3)) {
        CHECK(false, "atlas_init");
        return failures;
    }
    written.bits[(size_t)('#' - GLYPH_FIRST) * 6 + 4] = 255;
    if (write_test_atlas(&written)) {
        CHECK(atlas_load(&read, TEST_ATLAS) && read.cw == 2 && read.ch == 3,
              "atlas loads with its dims");
        CHECK(read.bits && read.bits[(size_t)('#' - GLYPH_FIRST) * 6 + 4] == 255,
              "glyph bits survive");
        remove(TEST_ATLAS);
    } else {
        CHECK(false, "cannot write " TEST_ATLAS " (run make from the repo root)");
    }
    atlas_free(&written);
    atlas_free(&read);
    return failures;
}

static int32_t test_only_baked_cell_sizes_have_an_atlas(void) {
    int32_t failures = 0;
    CHECK(atlas_is_baked(6, 12) && atlas_is_baked(3, 6), "the default cell and its half");
    CHECK(!atlas_is_baked(8, 12) && !atlas_is_baked(12, 12),
          "sizes the settings allow without one");
    return failures;
}

/* the glyph pass on a hidden window: one '#' must light pixels only inside its
 * own cell, in its colour */
static int32_t test_gl_glyph_lights_its_cell(void) {
    int32_t failures = 0;
    if (!display_available()) {
        puts("  gl picture: skipped (no display)");
        return failures;
    }
    Atlas world = { 0 }, fine = { 0 };
    ViewOut out = { 0 };
    bool opened = false;
    bool fixture = atlas_init(&world, CELL_W, CELL_H) &&
                   atlas_init(&fine, CELL_W / FINE_SCALE, CELL_H / FINE_SCALE) &&
                   view_out_init(&out, TEST_COLS - 1, TEST_ROWS - 1);
    if (!fixture) {
        CHECK(false, "gl test fixture");
        goto done;
    }
    memset(world.bits + (size_t)('#' - GLYPH_FIRST) * CELL_PX, 255,
           CELL_PX); /* '#' = a solid block */
    grid_put(&out.world, (CellPos){ INK_COL, INK_ROW }, cell_of('#', INK));
    opened = open_hidden_renderer(&world, &fine, &out);
    if (!opened) {
        CHECK(false, "hidden GL window + offscreen renderer");
        goto done;
    }
    failures += check_ink_lands_in_its_cell(&world, &fine, &out);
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

static bool display_available(void) {
    return getenv("DISPLAY") || getenv("WAYLAND_DISPLAY");
}

static GlrFrame test_frame(const Atlas *world, const Atlas *fine, const ViewOut *out) {
    GlrFrame f = { 0 };
    glr_frame_push(&f, &out->world, world, (Vec2){ 0, 0 }, false);
    glr_frame_push(&f, &out->fine, fine, (Vec2){ 0, 0 }, false);
    return f;
}

static bool open_hidden_renderer(const Atlas *world, const Atlas *fine, const ViewOut *out) {
    PlatformConfig pc = { TEST_FB_W, TEST_FB_H, WINDOW_HIDDEN };
    GlrConfig gc = { TEST_FB_W, TEST_FB_H, true };
    GlrFrame layout = test_frame(world, fine, out);
    if (!platform_open(pc)) {
        return false;
    }
    if (!glr_init(platform_gl_proc, gc, &layout)) {
        platform_close();
        return false;
    }
    return true;
}

/* draws the grid through the offscreen renderer and checks the read-back pixels */
static int32_t check_ink_lands_in_its_cell(const Atlas *world, const Atlas *fine,
                                           const ViewOut *out) {
    int32_t failures = 0;
    GlrFrame frame = test_frame(world, fine, out);
    glr_draw(&frame);
    CHECK(glr_read_ppm(TEST_PPM), "read back to ppm");
    PixelCount count;
    CHECK(count_ppm_pixels(TEST_PPM, &count), "ppm header and size");
    CHECK(count.lit == CELL_PX && count.outside == 0 && count.wrong == 0,
          "'#' lights exactly its own 6x12 cell in its colour");
    printf("  gl picture: %s\n", glr_renderer());
    remove(TEST_PPM);
    return failures;
}

static bool write_test_atlas(const Atlas *a) {
    FILE *f = fopen(TEST_ATLAS, "wb");
    if (!f) {
        return false;
    }
    uint32_t header[3] = { (uint32_t)a->cw, (uint32_t)a->ch, GLYPH_COUNT };
    size_t n = (size_t)GLYPH_COUNT * (size_t)a->cw * (size_t)a->ch;
    bool ok = fwrite("ATL1", 1, 4, f) == 4 && fwrite(header, 4, 3, f) == 3 &&
              fwrite(a->bits, 1, n, f) == n;
    return fclose(f) == 0 && ok;
}

/* counts non-black pixels: all, those outside the inked cell, those not in the
 * ink colour */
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
            bool in_cell = x >= INK_COL * CELL_W && x < (INK_COL + 1) * CELL_W &&
                           y >= INK_ROW * CELL_H && y < (INK_ROW + 1) * CELL_H;
            out_count->outside += !in_cell;
            out_count->wrong += r != INK.r || g != INK.g || b != INK.b;
        }
    }
    fclose(f);
    return ok;
}
