#include "check.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "glr.h"
#include "hash.h"
#include "hidden_gl.h"
#include "sky_view.h"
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
    bool lit; /* the frame carries `grade` */
    GlrGrade grade;
    bool overlay; /* the fine layer is drawn as an overlay */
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
static const Rgb WHITE = { 255, 255, 255 };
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
static bool render_and_read(const Picture *picture, PixelRect rect, Rgb *out_mean);
static bool count_ppm_pixels(const char *path, Probe probe, PixelCount *out_count);

static bool is_ink(const Atlas *atlas, uint8_t glyph, CellPos pixel);
static int32_t ink_in_row(const Atlas *atlas, uint8_t glyph, int32_t row);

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

/* the atlases the game loads: a line of strokes has no gap from one cell to the next, and a fill
 * covers its whole cell */
TEST(baked_strokes_reach_both_edges_of_their_cell_and_a_fill_all_of_it) {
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
                CHECK_INT(ink_in_row(&atlas, GLYPH_FILL, row), atlas.cw);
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

/* a white surface in light 1 comes out as (1 + 1/64) / 2 of full, 187.4 of 255 on the screen */
TEST_F(Picture, light_is_rolled_off_on_a_drawn_cell) {
    fixture->lit = true;
    fixture->grade = (GlrGrade){ .light = { 1, 1, 1 }, .colour = 1 };
    grid_put(&fixture->out.world, (CellPos){ INK_COL, INK_ROW }, cell_of('#', WHITE));
    Rgb seen;
    REQUIRE(render_and_read(fixture, INK_CELL, &seen));
    CHECK_INT(seen.r, 187);
    CHECK_INT(seen.g, 187);
    CHECK_INT(seen.b, 187);
}

TEST_F(Picture, stronger_light_is_brighter_and_never_clips) {
    static const float LIGHT[] = { 0.01f, 0.1f, 1, 8 };
    fixture->lit = true;
    grid_put(&fixture->out.world, (CellPos){ INK_COL, INK_ROW }, cell_of('#', FINE_INK));
    int32_t before = 0;
    for (size_t i = 0; i < sizeof LIGHT / sizeof LIGHT[0]; i++) {
        fixture->grade = (GlrGrade){ .light = { LIGHT[i], LIGHT[i], LIGHT[i] }, .colour = 1 };
        Rgb seen;
        REQUIRE(render_and_read(fixture, INK_CELL, &seen));
        CHECK(seen.r > before);
        CHECK(seen.r > seen.g && seen.g > seen.b);
        before = seen.r;
    }
    CHECK(before < SOLID);
}

/* mid grey, 0.2195 of white, in light 1, 0.5 and 0.25: rolled off to 0.1806, 0.0991, 0.0521 */
TEST_F(Picture, colour_of_the_light_reaches_the_screen) {
    fixture->lit = true;
    fixture->grade = (GlrGrade){ .light = { 1, 0.5f, 0.25f }, .colour = 1 };
    grid_put(&fixture->out.world, (CellPos){ INK_COL, INK_ROW },
             cell_of('#', (Rgb){ 128, 128, 128 }));
    Rgb seen;
    REQUIRE(render_and_read(fixture, INK_CELL, &seen));
    CHECK_NEAR(seen.r, 117, 1);
    CHECK_NEAR(seen.g, 89, 1);
    CHECK_NEAR(seen.b, 66, 1);
}

/* linear 0.05 rolls off to 0.0477, 64 of 255; '.' has no ink in the test's atlas */
TEST_F(Picture, sky_shows_through_thin_cells_and_not_through_solid_ones) {
    static const Rgbf RED_64 = { 0.05f, 0, 0 }, GREEN_64 = { 0, 0.05f, 0 };
    fixture->lit = true;
    fixture->grade = (GlrGrade){ .air = RED_64, .matter = GREEN_64, .colour = 1 };
    const FlaggedCell earth = { cell_of('.', WHITE), CELL_SOLID };
    const CellPos blade = { 0, 0 }, ground = { INK_COL, INK_ROW };
    grid_put_depth(&fixture->out.world, blade, 1, cell_of('.', WHITE));
    grid_put_flagged(&fixture->out.world, ground, 1, earth);
    Rgb thin, empty, solid;
    REQUIRE(render_and_read(fixture, (PixelRect){ 0, 0, CELL_W, CELL_H }, &thin));
    REQUIRE(render_and_read(fixture, (PixelRect){ CELL_W, 0, 2 * CELL_W, CELL_H }, &empty));
    REQUIRE(render_and_read(fixture, INK_CELL, &solid));
    CHECK_NEAR(thin.r, 64, 1);
    CHECK_NEAR(thin.g, 0, 1);
    CHECK_NEAR(empty.r, 64, 1);
    CHECK_NEAR(solid.r, 0, 1);
    CHECK_NEAR(solid.g, 64, 1);
}

/* a lantern in the figure's hand on a night as good as black, and the same cell unlit by itself */
TEST_F(Picture, emissive_cell_shines_in_its_own_colour_at_night) {
    fixture->lit = true;
    fixture->grade = (GlrGrade){ .light = { 0.001f, 0.001f, 0.001f } };
    PixelRect fine_cell = { INK_CELL.x0, INK_CELL.y0, INK_CELL.x0 + FINE_W, INK_CELL.y0 + FINE_H };
    const CellPos at = { INK_COL * FINE_SCALE, INK_ROW * FINE_SCALE };
    const FlaggedCell flame = { cell_of('#', FINE_INK), CELL_EMISSIVE };
    Rgb seen;
    grid_put_flagged(&fixture->out.fine, at, 5, flame);
    REQUIRE(render_and_read(fixture, fine_cell, &seen));
    CHECK_INT(seen.r, FINE_INK.r);
    CHECK_INT(seen.g, FINE_INK.g);
    CHECK_INT(seen.b, FINE_INK.b);
    grid_put_flagged(&fixture->out.world, (CellPos){ 0, 0 }, 5, flame); /* no figure before it */
    REQUIRE(render_and_read(fixture, (PixelRect){ 0, 0, CELL_W, CELL_H }, &seen));
    CHECK_INT(seen.r, FINE_INK.r);
    grid_put_depth(&fixture->out.fine, at, 1, flame.cell); /* something dark in front of it */
    REQUIRE(render_and_read(fixture, fine_cell, &seen));
    CHECK(seen.r < 20);
}

/* a level halfway between 64 and 65 comes out as a mix of both, not as steps of a flat area */
TEST_F(Picture, flat_sky_between_two_levels_is_dithered) {
    fixture->lit = true;
    fixture->grade = (GlrGrade){ .air = { 0.05104f, 0.05104f, 0.05104f }, .colour = 1 };
    const PixelRect all = { 0, 0, FB_W, FB_H };
    PixelCount lower, upper;
    REQUIRE(render_and_count(fixture, (Probe){ { 64, 64, 64 }, all }, &lower));
    REQUIRE(render_and_count(fixture, (Probe){ { 65, 65, 65 }, all }, &upper));
    CHECK_NEAR(lower.inside, FB_W * FB_H / 2, FB_W * FB_H / 10);
    CHECK_NEAR(upper.inside, FB_W * FB_H / 2, FB_W * FB_H / 10);
}

TEST_F(Picture, night_eyes_see_red_darker_than_green_and_both_as_blue_grey) {
    static const Rgb RED = { 255, 0, 0 }, GREEN = { 0, 255, 0 };
    fixture->lit = true;
    fixture->grade = (GlrGrade){ .light = { 1, 1, 1 }, .colour = 0 };
    Rgb red, green;
    grid_put(&fixture->out.world, (CellPos){ INK_COL, INK_ROW }, cell_of('#', RED));
    REQUIRE(render_and_read(fixture, INK_CELL, &red));
    grid_put(&fixture->out.world, (CellPos){ INK_COL, INK_ROW }, cell_of('#', GREEN));
    REQUIRE(render_and_read(fixture, INK_CELL, &green));
    CHECK(3 * red.g < green.g);
    CHECK(red.r < red.g && red.g < red.b);
    CHECK(green.r < green.g && green.g < green.b);
}

TEST_F(Picture, overlay_text_keeps_its_colour_in_the_dark) {
    fixture->lit = true;
    fixture->overlay = true;
    fixture->grade = (GlrGrade){ .light = { 0.01f, 0.01f, 0.01f } };
    PixelRect fine_cell = { INK_CELL.x0, INK_CELL.y0, INK_CELL.x0 + FINE_W, INK_CELL.y0 + FINE_H };
    grid_put(&fixture->out.fine, (CellPos){ INK_COL * FINE_SCALE, INK_ROW * FINE_SCALE },
             cell_of('#', FINE_INK));
    PixelCount count;
    REQUIRE(render_and_count(fixture, (Probe){ FINE_INK, fine_cell }, &count));
    CHECK_INT(count.inside, FINE_PX);
}

/* half a cell to the right and a quarter down, so the glyph lies over four cells */
#define SKY_COL (INK_COL + 0.5f)
#define SKY_ROW (INK_ROW + 0.25f)
static const PixelRect SKY_GLYPH = { INK_COL * CELL_W + 3, INK_ROW * CELL_H + 3,
                                     (INK_COL + 1) * CELL_W + 3, (INK_ROW + 1) * CELL_H + 3 };

TEST_F(Picture, sky_glyph_begins_at_any_pixel_and_does_not_scroll) {
    fixture->out.scroll = (Vec2){ 0.5f, 0.5f };
    sky_put(&fixture->out.sky, (ScreenPos){ SKY_COL, SKY_ROW, 1 }, cell_of('#', INK));
    PixelCount count;
    REQUIRE(render_and_count(fixture, (Probe){ INK, SKY_GLYPH }, &count));
    CHECK_INT(count.inside, CELL_PX);
    CHECK_INT(count.lit, CELL_PX);
}

/* each is kept in another cell, and must look as if it were in its own */
TEST_F(Picture, four_sky_glyphs_of_one_cell_all_show) {
    static const Rgb THIRD = { 0, 0, 255 }, FOURTH = { 0, 255, 0 };
    Grid *sky = &fixture->out.sky;
    PixelCount count;
    sky_put(sky, (ScreenPos){ INK_COL, INK_ROW, 1 }, cell_of('#', INK));
    sky_put(sky, (ScreenPos){ SKY_COL, INK_ROW, 1 }, cell_of('#', FINE_INK));
    const PixelRect right = { INK_CELL.x0 + 3, INK_CELL.y0, INK_CELL.x1 + 3, INK_CELL.y1 };
    REQUIRE(render_and_count(fixture, (Probe){ FINE_INK, right }, &count));
    CHECK_INT(count.inside, CELL_PX);
    CHECK_INT(count.lit, CELL_PX + 3 * CELL_H); /* they share half */
    sky_put(sky, (ScreenPos){ INK_COL, INK_ROW + 0.75f, 1 }, cell_of('#', THIRD));
    const PixelRect low = { INK_CELL.x0, INK_CELL.y0 + 9, INK_CELL.x1, INK_CELL.y1 + 9 };
    REQUIRE(render_and_count(fixture, (Probe){ THIRD, low }, &count));
    CHECK_INT(count.inside, CELL_PX - 6 * 3); /* its first 3 rows are mixed with the others */
    CHECK_INT(count.outside, 0);
    sky_put(sky, (ScreenPos){ SKY_COL, INK_ROW + 0.75f, 1 }, cell_of('#', FOURTH));
    const PixelRect low_right = { low.x0 + 3, low.y0, low.x1 + 3, low.y1 };
    REQUIRE(render_and_count(fixture, (Probe){ FOURTH, low_right }, &count));
    CHECK_INT(count.inside, 3 * 9); /* alone in the right half below the second */
    CHECK_INT(count.outside, 0);
}

TEST_F(Picture, sky_glyph_adds_its_light_to_the_air) {
    fixture->lit = true;
    fixture->grade = (GlrGrade){ .air = { 0.2f, 0.2f, 0.2f }, .colour = 1 };
    Rgb air, glyph;
    REQUIRE(render_and_read(fixture, SKY_GLYPH, &air));
    sky_put(&fixture->out.sky, (ScreenPos){ SKY_COL, SKY_ROW, 1 }, cell_of('#', INK));
    REQUIRE(render_and_read(fixture, SKY_GLYPH, &glyph));
    CHECK(air.r > 50);
    CHECK_NEAR(glyph.r - air.r, INK.r, 1);
    CHECK_NEAR(glyph.g - air.g, INK.g, 1);
    CHECK_NEAR(glyph.b - air.b, INK.b, 1);
}

/* earth fills the left of the glyph with a cell that has no ink, a figure inks a part of the rest
 */
TEST_F(Picture, sky_glyph_is_hidden_by_solid_cells_and_by_ink) {
    sky_put(&fixture->out.sky, (ScreenPos){ SKY_COL, SKY_ROW, 1 }, cell_of('#', INK));
    const CellPos earth = { INK_COL, INK_ROW };
    const CellPos figure = { (INK_COL + 1) * FINE_SCALE, INK_ROW * FINE_SCALE + 1 };
    grid_put_flagged(&fixture->out.world, earth, 0, (FlaggedCell){ cell_of(' ', INK), CELL_SOLID });
    grid_put(&fixture->out.fine, figure, cell_of('#', FINE_INK));
    PixelCount count;
    REQUIRE(render_and_count(fixture, (Probe){ INK, SKY_GLYPH }, &count));
    CHECK_INT(count.inside, CELL_PX - 3 * 9 - 3 * 6);
    CHECK_INT(count.outside, 0);
    REQUIRE(render_and_count(fixture, (Probe){ FINE_INK, SKY_GLYPH }, &count));
    CHECK_INT(count.inside + count.outside, FINE_PX); /* the figure keeps its own colour */
}

/* a cell of hers without ink where she is solid: no star may be seen in the gaps of her glyphs */
TEST_F(Picture, no_star_shines_through_the_hero) {
    sky_put(&fixture->out.sky, (ScreenPos){ INK_COL, INK_ROW, 1 }, cell_of('#', INK));
    const CellPos hers = { INK_COL * FINE_SCALE, INK_ROW * FINE_SCALE };
    grid_put_flagged(&fixture->out.hero, hers, 0, (FlaggedCell){ cell_of(' ', INK), CELL_SOLID });
    PixelCount count;
    REQUIRE(render_and_count(fixture, (Probe){ INK, INK_CELL }, &count));
    CHECK_INT(count.lit, CELL_PX - FINE_PX);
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
    frame.layers[1].overlay = picture->overlay;
    frame.lit = picture->lit;
    frame.grade = picture->grade;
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

/* draws the picture and averages the read-back pixels of one rectangle */
static bool render_and_read(const Picture *picture, PixelRect rect, Rgb *out_mean) {
    const char *path = test_tmp_path("picture.ppm");
    GlrFrame frame = picture_frame(picture);
    glr_draw(&frame);
    FILE *f = glr_read_ppm(path) ? fopen(path, "rb") : NULL;
    static uint8_t px[FB_H][FB_W][3];
    long pixels = (long)sizeof px;
    bool ok = f && fseek(f, -pixels, SEEK_END) == 0 && fread(px, sizeof px, 1, f) == 1;
    if (f) {
        fclose(f);
    }
    int32_t sum[3] = { 0 }, count = 0;
    for (int32_t y = rect.y0; ok && y < rect.y1; y++) {
        for (int32_t x = rect.x0; x < rect.x1; x++) {
            for (int32_t i = 0; i < 3; i++) {
                sum[i] += px[y][x][i];
            }
            count++;
        }
    }
    if (ok) {
        *out_mean = (Rgb){ (uint8_t)(sum[0] / count), (uint8_t)(sum[1] / count),
                           (uint8_t)(sum[2] / count) };
    }
    return ok;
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
