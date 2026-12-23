#include "check.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "glr.h"
#include "hash.h"
#include "hidden_gl.h"
#include "view.h"
#include "view_layers.h"

#define FB_W 60 /* a 10 x 3 grid of 6x12 cells */
#define FB_H 36
#define COLS 10
#define ROWS 3
#define CELL_W 6
#define CELL_H 12
#define CELL_PX (CELL_W * CELL_H)
#define FINE_W (CELL_W / FINE_SCALE)
#define FINE_H (CELL_H / FINE_SCALE)
#define FINE_PX (FINE_W * FINE_H)
#define INK_COL 3 /* the one inked world cell */
#define INK_ROW 1
#define ATLAS_HEADER_BYTES 16
#define SOLID 255
#define SCREEN_W 1920
#define SCREEN_H 1080
#define HAIR_PX 0.02f
#define SCROLL_STEP_PX 0.0078125f /* 1/128, see pixel_of in glr.c */
#define DECIDING_PX 0.497f        /* from here on it takes the next pixel */

typedef struct {
    Atlas world, fine;
    ViewOut out;
    bool gl_open;
} Picture;

typedef struct {
    int32_t x0, y0, x1, y1; /* x1, y1 exclusive */
} PixelRect;

typedef struct {
    Rgb colour;
    PixelRect rect;
} Probe;

typedef struct {
    int32_t lit;     /* every pixel that is not black */
    int32_t inside;  /* pixels of the probe's colour inside its rect */
    int32_t outside; /* pixels of the probe's colour outside it */
} PixelCount;

static const Rgb INK = { 10, 20, 30 };
static const Rgb FINE_INK = { 200, 100, 50 };
static const PixelRect INK_CELL = { INK_COL * CELL_W, INK_ROW * CELL_H, (INK_COL + 1) * CELL_W,
                                    (INK_ROW + 1) * CELL_H };

static char glr_name[32]; /* the card that has drawn */

static int32_t pixels_that_differ(int32_t cw, int32_t ch, Vec2 scroll_px, Vec2 other_px,
                                  const char *path);
static uint8_t *drawn_with(GlrFrame *frame, Vec2 scroll_cells, const char *path);
static bool picture_setup(Picture *fixture);
static void picture_teardown(Picture *fixture);
static void make_glyph_solid(Atlas *atlas, char glyph);
static bool write_atlas_file(const char *path, const Atlas *atlas, size_t body_bytes);
static GlrFrame picture_frame(const Picture *picture);
static bool render_and_count(const Picture *picture, Probe probe, PixelCount *out_count);
static bool count_ppm_pixels(const char *path, Probe probe, PixelCount *out_count);

FIXTURE(Picture, picture_setup, picture_teardown)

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

TEST_F(Picture, glyph_lights_exactly_its_own_cell_in_its_colour) {
    PixelCount count;
    grid_put(&fixture->out.world, (CellPos){ INK_COL, INK_ROW }, cell_of('#', INK));
    REQUIRE(render_and_count(fixture, (Probe){ INK, INK_CELL }, &count));
    CHECK_INT(count.lit, CELL_PX);
    CHECK_INT(count.inside, CELL_PX);
    CHECK_INT(count.outside, 0);
}

TEST_F(Picture, empty_grids_draw_a_black_frame) {
    PixelCount count;
    REQUIRE(render_and_count(fixture, (Probe){ INK, INK_CELL }, &count));
    CHECK_INT(count.lit, 0);
}

/* the fine cell is the top-left quarter of the inked world cell */
TEST_F(Picture, fine_glyph_covers_the_world_glyph_under_it) {
    PixelCount fine_count, world_count;
    PixelRect fine_cell = { INK_CELL.x0, INK_CELL.y0, INK_CELL.x0 + FINE_W, INK_CELL.y0 + FINE_H };
    grid_put(&fixture->out.world, (CellPos){ INK_COL, INK_ROW }, cell_of('#', INK));
    grid_put(&fixture->out.fine, (CellPos){ INK_COL * FINE_SCALE, INK_ROW * FINE_SCALE },
             cell_of('#', FINE_INK));
    REQUIRE(render_and_count(fixture, (Probe){ FINE_INK, fine_cell }, &fine_count));
    REQUIRE(render_and_count(fixture, (Probe){ INK, INK_CELL }, &world_count));
    CHECK_INT(fine_count.inside, FINE_PX);
    CHECK_INT(fine_count.outside, 0);
    CHECK_INT(world_count.inside, CELL_PX - FINE_PX);
    CHECK_INT(world_count.lit, CELL_PX);
}

/* a scroll of half a cell east and a quarter south moves the picture 3 px left and up */
TEST_F(Picture, scroll_moves_the_picture_by_a_fraction_of_a_cell) {
    PixelCount count;
    fixture->out.scroll = (Vec2){ 0.5f, 0.25f };
    int32_t shift_x = CELL_W / 2, shift_y = CELL_H / 4;
    PixelRect shifted = { INK_CELL.x0 - shift_x, INK_CELL.y0 - shift_y, INK_CELL.x1 - shift_x,
                          INK_CELL.y1 - shift_y };
    grid_put(&fixture->out.world, (CellPos){ INK_COL, INK_ROW }, cell_of('#', INK));
    REQUIRE(render_and_count(fixture, (Probe){ INK, shifted }, &count));
    CHECK_INT(count.lit, CELL_PX);
    CHECK_INT(count.inside, CELL_PX);
    CHECK_INT(count.outside, 0);
}

/* the figure layer must stay registered with the ground while the camera scrolls */
TEST_F(Picture, fine_layer_scrolls_by_the_same_pixels_as_the_world_layer) {
    PixelCount count;
    fixture->out.scroll = (Vec2){ 0.5f, 0.25f };
    int32_t shift_x = CELL_W / 2, shift_y = CELL_H / 4;
    PixelRect shifted = { INK_CELL.x0 - shift_x, INK_CELL.y0 - shift_y,
                          INK_CELL.x0 - shift_x + FINE_W, INK_CELL.y0 - shift_y + FINE_H };
    grid_put(&fixture->out.fine, (CellPos){ INK_COL * FINE_SCALE, INK_ROW * FINE_SCALE },
             cell_of('#', FINE_INK));
    REQUIRE(render_and_count(fixture, (Probe){ FINE_INK, shifted }, &count));
    CHECK_INT(count.lit, FINE_PX);
    CHECK_INT(count.inside, FINE_PX);
    CHECK_INT(count.outside, 0);
}

/* Scrolled by exactly half a pixel, every pixel of the screen looks at the border between two
 * pixels of the atlas, and in the first column of a cell one of them belongs to another glyph.
 * Rounding must not decide: the picture is the one that a scroll a hair beside it gives, one step
 * before the half it is still the one from before, and where that changes it changes for all. A
 * wrong column of a real glyph often looks like the right one, so this atlas has random bits. */
TEST(scroll_by_half_a_pixel_is_like_one_a_hair_beside_it) {
    static const int32_t CELL_WIDTHS[] = { 2, 3, 6, 12 }; /* twice as high: 2x4 to 12x24 */
    const char *path = test_tmp_path("scrolled.ppm");
    if (!hidden_gl_display_available()) {
        test_skip(TEST_SITE("no display for the hidden GL window"));
        return;
    }
    for (int32_t i = 0; i < 4; i++) {
        const int32_t cw = CELL_WIDTHS[i], ch = 2 * cw;
        const Vec2 last = { (float)cw - 0.5f, (float)ch - 0.5f };
        const float below = 0.5f - SCROLL_STEP_PX;
        const struct {
            Vec2 at;
            float to_beside;
        } scrolls[] = { { { 0.5f, 0.5f }, HAIR_PX },
                        { last, HAIR_PX },
                        { { below, below }, -HAIR_PX },
                        { { DECIDING_PX, DECIDING_PX }, HAIR_PX } };
        for (int32_t k = 0; k < 4; k++) {
            const Vec2 at = scrolls[k].at;
            const Vec2 beside = { at.x + scrolls[k].to_beside, at.y + scrolls[k].to_beside };
            const int32_t differing = pixels_that_differ(cw, ch, at, beside, path);
            printf("    %s, %dx%d, scroll %.4f %.4f: %d pixels differ\n", glr_name, cw, ch,
                   (double)at.x, (double)at.y, differing);
            CHECK_INT(differing, 0);
        }
    }
}

static bool picture_setup(Picture *fixture) {
    if (!hidden_gl_display_available()) {
        test_skip(TEST_SITE("no display for the hidden GL window"));
        return false;
    }
    bool ready = atlas_init(&fixture->world, CELL_W, CELL_H) &&
                 atlas_init(&fixture->fine, FINE_W, FINE_H) &&
                 view_out_init(&fixture->out, COLS - 1, ROWS - 1);
    if (!ready) {
        return false;
    }
    make_glyph_solid(&fixture->world, '#');
    make_glyph_solid(&fixture->fine, '#');
    GlrFrame layout = picture_frame(fixture);
    fixture->gl_open = hidden_gl_open((FramebufferSize){ FB_W, FB_H }, &layout);
    return fixture->gl_open;
}

static void picture_teardown(Picture *fixture) {
    if (fixture->gl_open) {
        hidden_gl_close();
    }
    view_out_free(&fixture->out);
    atlas_free(&fixture->world);
    atlas_free(&fixture->fine);
}

/* built by the function the game builds its frame with */
static GlrFrame picture_frame(const Picture *picture) {
    GlrFrame frame = { 0 };
    view_out_push_layers(&picture->out, (ViewAtlases){ &picture->world, &picture->fine }, &frame);
    return frame;
}

static void make_glyph_solid(Atlas *atlas, char glyph) {
    size_t glyph_px = (size_t)atlas->cw * (size_t)atlas->ch;
    memset(atlas->bits + (size_t)(glyph - GLYPH_FIRST) * glyph_px, SOLID, glyph_px);
}

/* a full screen of random cells of one size, drawn with each of two scrolls; -1: it failed */
static int32_t pixels_that_differ(int32_t cw, int32_t ch, Vec2 scroll_px, Vec2 other_px,
                                  const char *path) {
    Atlas atlas = { 0 };
    Grid grid = { 0 };
    GlrFrame frame = { 0 };
    int32_t differing = -1;
    if (atlas_init(&atlas, cw, ch) && grid_init(&grid, SCREEN_W / cw + 1, SCREEN_H / ch + 1)) {
        for (int32_t i = 0; i < GLYPH_COUNT * cw * ch; i++) {
            atlas.bits[i] = hash_u32((uint32_t)i) & 1 ? SOLID : 0;
        }
        for (int32_t i = 0; i < grid.cols * grid.rows; i++) {
            const uint32_t bits = hash_u32((uint32_t)i);
            grid.cells[i] =
                (Cell){ (uint8_t)(1 + bits % (GLYPH_COUNT - 1)), (uint8_t)(bits >> 8 | 64),
                        (uint8_t)(bits >> 16 | 64), (uint8_t)(bits >> 24 | 64) };
        }
        glr_frame_push(&frame, &grid, &atlas, (Vec2){ 0, 0 }, false);
        if (hidden_gl_open((FramebufferSize){ SCREEN_W, SCREEN_H }, &frame)) {
            const Vec2 per_px = { 1 / (float)cw, 1 / (float)ch };
            snprintf(glr_name, sizeof glr_name, "%s", glr_renderer_short());
            const Vec2 scroll = { scroll_px.x * per_px.x, scroll_px.y * per_px.y };
            const Vec2 other_scroll = { other_px.x * per_px.x, other_px.y * per_px.y };
            uint8_t *one = drawn_with(&frame, scroll, path);
            uint8_t *other = drawn_with(&frame, other_scroll, path);
            differing = one && other ? 0 : -1;
            for (int32_t i = 0; differing >= 0 && i < SCREEN_W * SCREEN_H; i++) {
                differing += memcmp(one + 3 * i, other + 3 * i, 3) != 0;
            }
            free(one);
            free(other);
            hidden_gl_close();
        }
    }
    atlas_free(&atlas);
    grid_free(&grid);
    return differing;
}

/* the pixels of the picture, to be freed; NULL: it failed */
static uint8_t *drawn_with(GlrFrame *frame, Vec2 scroll_cells, const char *path) {
    const size_t bytes = 3 * (size_t)SCREEN_W * (size_t)SCREEN_H;
    frame->layers[0].scroll_cells = scroll_cells;
    glr_draw(frame);
    uint8_t *pixels = malloc(bytes);
    FILE *f = glr_read_ppm(path) ? fopen(path, "rb") : NULL;
    const bool ok =
        pixels && f && fseek(f, -(long)bytes, SEEK_END) == 0 && fread(pixels, 1, bytes, f) == bytes;
    if (f) {
        fclose(f);
    }
    if (!ok) {
        free(pixels);
        return NULL;
    }
    return pixels;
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

/* draws the picture's grids through the offscreen renderer and counts the read-back pixels */
static bool render_and_count(const Picture *picture, Probe probe, PixelCount *out_count) {
    const char *path = test_tmp_path("picture.ppm");
    GlrFrame frame = picture_frame(picture);
    glr_draw(&frame);
    return glr_read_ppm(path) && count_ppm_pixels(path, probe, out_count);
}

static bool count_ppm_pixels(const char *path, Probe probe, PixelCount *out_count) {
    *out_count = (PixelCount){ 0, 0, 0 };
    FILE *f = fopen(path, "rb");
    if (!f) {
        return false;
    }
    char magic[3] = { 0 };
    int32_t w = 0, h = 0, maxval = 0;
    bool ok = fscanf(f, "%2s %d %d %d", magic, &w, &h, &maxval) == 4 && fgetc(f) != EOF;
    ok = ok && !strcmp(magic, "P6") && w == FB_W && h == FB_H;
    for (int32_t y = 0; ok && y < h; y++) {
        for (int32_t x = 0; x < w; x++) {
            int32_t r = fgetc(f), g = fgetc(f), b = fgetc(f);
            PixelRect rect = probe.rect;
            bool in_rect = x >= rect.x0 && x < rect.x1 && y >= rect.y0 && y < rect.y1;
            bool in_colour = r == probe.colour.r && g == probe.colour.g && b == probe.colour.b;
            out_count->lit += r || g || b;
            out_count->inside += in_colour && in_rect;
            out_count->outside += in_colour && !in_rect;
        }
    }
    fclose(f);
    return ok;
}
