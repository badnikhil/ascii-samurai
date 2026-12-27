#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "check.h"

#include "glr.h"
#include "glr_fixture.h"
#include "hash.h"
#include "hidden_gl.h"
#include "view.h"

#define SCREEN_W 1920
#define SCREEN_H 1080
#define HAIR_PX 0.02f
#define SCROLL_STEP_PX 0.0078125f /* 1/128, see pixel_of in glr.c */
#define DECIDING_PX 0.497f        /* from here on it takes the next pixel */

static char glr_name[32]; /* the card that has drawn */

static int32_t pixels_that_differ(int32_t cw, int32_t ch, Vec2 scroll_px, Vec2 other_px,
                                  const char *path);
static uint8_t *drawn_with(GlrFrame *frame, Vec2 scroll_cells, const char *path);

FIXTURE(Picture, picture_setup, picture_teardown)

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

/* half of the steps is a quarter of the ink's light: 0.25 rolls off to 0.2008, 123 of 255. It stays
 * under a figure's thin cell, and the plain dark earth round it is not in it */
TEST_F(Picture, paper_has_the_colour_of_the_ink_at_the_part_that_the_cell_says) {
    fixture->lit = true;
    fixture->grade = (GlrGrade){ .light = { 1, 1, 1 }, .matter = { 0, 0, 1 }, .colour = 1 };
    const uint8_t half = cell_paper(CELL_PAPER_STEPS / 2);
    const FlaggedCell sand = { cell_of('.', (Rgb){ SOLID, 0, 0 }), (uint8_t)(CELL_SOLID | half) };
    grid_put_flagged(&fixture->out.world, (CellPos){ INK_COL, INK_ROW }, 1, sand);
    Rgb seen;
    REQUIRE(render_and_read(fixture, INK_CELL, &seen));
    CHECK_NEAR(seen.r, 123, 1);
    CHECK_NEAR(seen.g, 0, 1);
    CHECK_NEAR(seen.b, 0, 1);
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
